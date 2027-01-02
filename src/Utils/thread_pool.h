#pragma once
#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <vector>
#include <thread>
#include <atomic>
#include <semaphore>

#include <iostream>
#include <limits>
#include <memory>
#include <stdexcept>
#include <string_view>

class PoolDispatchProbe
{
    struct Bucket
    {
        std::uint64_t calls = 0;
        std::uint64_t total_items = 0;
        std::uint64_t total_nanoseconds = 0;
        std::uint64_t min_nanoseconds = std::numeric_limits<std::uint64_t>::max();
        std::uint64_t max_nanoseconds = 0;
    };

    static constexpr std::array<std::size_t, 11> upper_bounds_{
        0, 256, 512, 1024, 2048, 4096, 8192, 16384, 32768, 65536, 100000
    };
    static constexpr std::array<std::string_view, 12> bucket_names_{
        "0", "1-256", "257-512", "513-1024", "1025-2048", "2049-4096",
        "4097-8192", "8193-16384", "16385-32768", "32769-65536",
        "65537-100000", ">100000"
    };

    const char* name_;
    std::array<std::array<Bucket, 2>, 12> buckets_{};
    bool next_direct_ = false;

    static std::size_t bucket_for(const std::size_t items)
    {
        if (items == 0)
            return 0;

        for (std::size_t i = 1; i < upper_bounds_.size(); ++i)
            if (items <= upper_bounds_[i])
                return i;

        return upper_bounds_.size();
    }

public:
    explicit PoolDispatchProbe(const char* name) : name_(name) {}

    bool use_direct_next()
    {
        const bool use_direct = next_direct_;
        next_direct_ = !next_direct_;
        return use_direct;
    }

    void record(
        const std::size_t items,
        const std::chrono::steady_clock::time_point started,
        const bool direct)
    {
        const auto elapsed = std::chrono::duration_cast<std::chrono::nanoseconds>(
            std::chrono::steady_clock::now() - started).count();
        const auto nanoseconds = static_cast<std::uint64_t>(elapsed);
        Bucket& bucket = buckets_[bucket_for(items)][direct ? 1 : 0];

        ++bucket.calls;
        bucket.total_items += static_cast<std::uint64_t>(items);
        bucket.total_nanoseconds += nanoseconds;
        bucket.min_nanoseconds = std::min(bucket.min_nanoseconds, nanoseconds);
        bucket.max_nanoseconds = std::max(bucket.max_nanoseconds, nanoseconds);
    }

    ~PoolDispatchProbe()
    {
        for (std::size_t i = 0; i < buckets_.size(); ++i)
        {
            for (std::size_t mode = 0; mode < buckets_[i].size(); ++mode)
            {
                const Bucket& bucket = buckets_[i][mode];
                if (bucket.calls == 0)
                    continue;

                const double calls = static_cast<double>(bucket.calls);
                std::cout << "[pool timing] " << name_
                    << " mode=" << (mode == 0 ? "pooled" : "direct")
                    << " items=" << bucket_names_[i]
                    << " calls=" << bucket.calls
                    << " avg_items=" << static_cast<double>(bucket.total_items) / calls
                    << " avg_us=" << static_cast<double>(bucket.total_nanoseconds) / calls / 1000.0
                    << " min_us=" << static_cast<double>(bucket.min_nanoseconds) / 1000.0
                    << " max_us=" << static_cast<double>(bucket.max_nanoseconds) / 1000.0
                    << '\n';
            }
        }
    }
};

class BarrierThreadPool
{
    struct Worker
    {
        std::counting_semaphore<1> start_sem{ 0 };
        int job_index = 0;          // which job this worker runs
        std::thread thread;
    };

    std::vector<std::unique_ptr<Worker>> workers_;
    const std::vector<std::function<void()>>* jobs_ = nullptr;  // non-owning ptr
    std::atomic<int>  pending_{ 0 };
    std::binary_semaphore all_done_sem_{ 0 };
    int  job_count_ = 0;

    std::atomic<bool> stop_{ false };

public:
    BarrierThreadPool() = default;

    explicit BarrierThreadPool(int n)
    {
        workers_.reserve(n);
        for (int i = 0; i < n; ++i)
        {
            auto& w = workers_.emplace_back(std::make_unique<Worker>());
            w->job_index = i;
            w->thread = std::thread([this, &worker = *w]
                {
                    while (true)
                    {
                        worker.start_sem.acquire();
                        if (stop_) return;

                        (*jobs_)[worker.job_index]();  // index directly into stored ptr

                        if (pending_.fetch_sub(1, std::memory_order_acq_rel) == 1)
                            all_done_sem_.release();
                    }
                });
        }
    }

    ~BarrierThreadPool()
    {
        stop_.store(true, std::memory_order_release);

        // Wake every worker so it can see stop_ and exit.
        for (auto& worker : workers_)
            worker->start_sem.release();

        // Wait for all threads to finish.
        for (auto& worker : workers_)
        {
            if (worker->thread.joinable())
                worker->thread.join();
        }
    }

    // Call once at init, not every frame
    void set_jobs(const std::vector<std::function<void()>>& jobs)
    {
        if (jobs.size() > workers_.size())
            throw std::invalid_argument("BarrierThreadPool::set_jobs: more jobs than workers");

        jobs_ = &jobs;
        job_count_ = (int)jobs.size();
    }

    void set_jobs(std::vector<std::function<void()>>&&) = delete;   // would dangle

    // Just signal and wait — no copies, no allocation
    void run_and_wait()
    {
        if (job_count_ == 0) return;   // nothing to run; otherwise all_done_sem_ is never released

        pending_.store(job_count_, std::memory_order_release);
        for (int i = 0; i < job_count_; ++i)
            workers_[i]->start_sem.release();
        all_done_sem_.acquire();
    }
};