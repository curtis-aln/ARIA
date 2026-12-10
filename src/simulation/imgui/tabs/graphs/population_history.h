#pragma once
#include <algorithm>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <numeric>
#include <string>
#include <vector>
#include "imgui.h"

struct PopulationEvent
{
    float       time = 0.f;
    std::string label = {};
    ImVec4      color = { 1.f, 0.8f, 0.2f, 1.f };
};

namespace population_history_detail
{
    // Removes up to `count` elements from the front (everything, if there are fewer).
    inline void drop_oldest(std::vector<float>& series, const size_t count)
    {
        series.erase(series.begin(), series.begin() + static_cast<std::ptrdiff_t>(std::min(count, series.size())));
    }
}

// ── Misc per-sample averages ──────────────────────────────────────────────────
struct MiscSeries
{
    std::vector<float> mut_strength = {};
    std::vector<float> avg_offspring = {};
    std::vector<float> avg_lifetime = {};
    std::vector<float> avg_cells = {};
    std::vector<float> avg_springs = {};
    std::vector<float> avg_energy = {};

    void push(const float mutation_strength, const float avg_offspring_count,
        const float avg_lifetime_frames, const float avg_cell_count, const float avg_spring_count,
        const float avg_energy_level)
    {
        mut_strength.push_back(mutation_strength);
        avg_offspring.push_back(avg_offspring_count);
        avg_lifetime.push_back(avg_lifetime_frames);
        avg_cells.push_back(avg_cell_count);
        avg_springs.push_back(avg_spring_count);
        avg_energy.push_back(avg_energy_level);
    }

    // Calls fn(column_name, series) for every series, in CSV column order.
    // Add a new series here and eviction, reset and export pick it up.
    template <typename Fn> void visit_series(Fn&& fn) { visit(*this, fn); }
    template <typename Fn> void visit_series(Fn&& fn) const { visit(*this, fn); }

    size_t size() const { return mut_strength.size(); }

private:
    template <typename Self, typename Fn>
    static void visit(Self& self, Fn& fn)
    {
        fn("mut_strength", self.mut_strength);
        fn("avg_offspring", self.avg_offspring);
        fn("avg_lifetime", self.avg_lifetime);
        fn("avg_cells", self.avg_cells);
        fn("avg_springs", self.avg_springs);
        fn("avg_energy", self.avg_energy);
    }
};

// ── Main history ──────────────────────────────────────────────────────────────
struct PopulationHistory
{
    // ── Tunables — everything that shapes sampling/eviction lives here ────
    static constexpr size_t k_max_samples = 38192;            // samples kept before eviction
    static constexpr size_t k_evict_chunk = 512;              // evicting in chunks makes the O(n) erase cost ~n/chunk per push
    static constexpr int    k_frame_stride = 150;             // record 1 sample every N sim frames
    static constexpr int    k_spike_delta = 20;               // protozoa change that creates an event
    static constexpr float  k_event_cooldown_frames = 3000.f; // min frames between auto-events
    // ^ tune to taste: frames = seconds * your sim's tick rate, not wall-clock seconds.

    // `time` holds the raw simulation frame number the sample was taken at.
    // Everything in this struct is frame-indexed — there is no seconds unit
    // anywhere in here, on purpose, so callers can't accidentally mix scales.
    // All series below are index-aligned with `time`.
    std::vector<float> time = {};
    std::vector<float> protozoa = {};
    std::vector<float> food = {};
    std::vector<float> total = {};          // protozoa + food
    std::vector<float> avg_gen = {};
    std::vector<float> min_gen = {};
    std::vector<float> max_gen = {};
    std::vector<float> cell_matter = {};
    std::vector<float> springs = {};
    MiscSeries         misc = {};

    std::vector<float> gen_distribution = {}; // every organism's generation at the latest sample (not a time series)

    std::vector<PopulationEvent> events = {};

    // ── Recording ────────────────────────────────────────────────────────────

    // Call this once per simulation tick — every tick, unconditionally.
    // PopulationHistory owns the sampling cadence internally (k_frame_stride)
    // so callers never need their own throttle counter. Population and misc
    // stats are pushed together in the same call so the two series can never
    // drift out of index-alignment with each other or with `time`.
    // Returns true if a sample was actually recorded this call.
    bool push(const int protozoa_count, const int food_count, const std::vector<float>& generations,
        const float mutation_strength, const float avg_offspring,
        const float avg_lifetime, const float avg_cells, const float avg_springs, const float avg_energy,
        const float total_cell_matter, const float total_springs)
    {
        ++m_frame_counter_;
        if (m_frame_counter_ % k_frame_stride != 0)
            return false;

        if (time.size() >= k_max_samples)
            evict_oldest();

        const float frame = static_cast<float>(m_frame_counter_);
        const int previous_protozoa = protozoa.empty() ? protozoa_count : static_cast<int>(protozoa.back());

        time.push_back(frame);
        protozoa.push_back(static_cast<float>(protozoa_count));
        food.push_back(static_cast<float>(food_count));
        total.push_back(static_cast<float>(protozoa_count + food_count));
        cell_matter.push_back(total_cell_matter);
        springs.push_back(total_springs);
        misc.push(mutation_strength, avg_offspring, avg_lifetime, avg_cells, avg_springs, avg_energy);

        const GenerationStats gen = summarize_generations(generations);
        avg_gen.push_back(gen.avg);
        min_gen.push_back(gen.min);
        max_gen.push_back(gen.max);
        gen_distribution = generations; // only runs on sampled frames, past the stride early-out

        record_spike_event(frame, previous_protozoa, protozoa_count);
        return true;
    }

    void add_manual_event(const float frame, std::string label,
        const ImVec4 color = ImVec4{ 1.f, 0.8f, 0.2f, 1.f })
    {
        events.push_back({ frame, std::move(label), color });
    }

    void reset()
    {
        visit_series([](const char*, std::vector<float>& series) { series.clear(); });
        gen_distribution.clear();
        events.clear();
        m_frame_counter_ = 0;
    }

    // ── Queries ──────────────────────────────────────────────────────────────

    size_t size() const { return time.size(); }

    // Authoritative "now", in the same frame unit `time` is stored in. Use
    // this for the live edge of the graph instead of a separately-tracked
    // counter, so the visible window can never desync from the data.
    uint64_t current_frame() const { return m_frame_counter_; }

    // Returns the [begin, begin+count) slice of the sample arrays whose
    // time falls within [x_min, x_max]. O(log n) via binary search since
    // `time` is monotonically increasing. Callers should plot only this
    // slice instead of the full history — otherwise vertex count grows
    // without bound as the sim runs longer, regardless of what's on screen.
    void window_bounds(const float x_min, const float x_max, size_t& begin, size_t& count) const
    {
        const auto lo = std::lower_bound(time.begin(), time.end(), x_min);
        const auto hi = std::upper_bound(time.begin(), time.end(), x_max);
        begin = static_cast<size_t>(lo - time.begin());
        count = (hi > lo) ? static_cast<size_t>(hi - lo) : 0;
    }

    // ── Band helper ───────────────────────────────────────────────────────────

    // Computes a sliding-window min/max band over `src`.
    // Caller should cache the result and only call when `size()` changes.
    static void compute_band(const std::vector<float>& src,
        std::vector<float>& lo,
        std::vector<float>& hi,
        const size_t half_window = 60)
    {
        const size_t n = src.size();
        lo.resize(n);
        hi.resize(n);
        for (size_t i = 0; i < n; ++i)
        {
            const size_t first = (i >= half_window) ? i - half_window : 0;
            const size_t last = std::min(i + half_window, n - 1);
            lo[i] = *std::min_element(src.begin() + first, src.begin() + last + 1);
            hi[i] = *std::max_element(src.begin() + first, src.begin() + last + 1);
        }
    }

    // ── Export ────────────────────────────────────────────────────────────────

    // One row per sample; the columns are exactly the series visited by visit_series().
    // Returns false if the file couldn't be written.
    bool export_csv(const std::string& path) const
    {
        std::ofstream file(path);
        if (!file)
            return false;

        const char* separator = "";
        visit_series([&](const char* column, const std::vector<float>&)
            {
                file << separator << column;
                separator = ",";
            });
        file << '\n';

        for (size_t row = 0; row < size(); ++row)
        {
            separator = "";
            visit_series([&](const char*, const std::vector<float>& series)
                {
                    file << separator;
                    write_float(file, series[row]);
                    separator = ",";
                });
            file << '\n';
        }
        return file.good();
    }

    // Calls fn(column_name, series) for every time-aligned series, in CSV column order.
    // Eviction, reset and export all go through this, so they can't drift apart.
    template <typename Fn> void visit_series(Fn&& fn) { visit(*this, fn); }
    template <typename Fn> void visit_series(Fn&& fn) const { visit(*this, fn); }

private:
    struct GenerationStats { float avg = 0.f, min = 0.f, max = 0.f; };

    uint64_t m_frame_counter_ = 0; // raw sim ticks seen; only every k_frame_stride'th is recorded

    template <typename Self, typename Fn>
    static void visit(Self& self, Fn& fn)
    {
        fn("frame", self.time);
        fn("protozoa", self.protozoa);
        fn("food", self.food);
        fn("total", self.total);
        fn("avg_gen", self.avg_gen);
        fn("min_gen", self.min_gen);
        fn("max_gen", self.max_gen);
        fn("cell_matter", self.cell_matter);
        fn("springs", self.springs);
        self.misc.visit_series(fn);
    }

    static GenerationStats summarize_generations(const std::vector<float>& generations)
    {
        if (generations.empty())
            return {};

        const auto [lowest, highest] = std::minmax_element(generations.begin(), generations.end());
        const double sum = std::accumulate(generations.begin(), generations.end(), 0.0);
        return { static_cast<float>(sum / static_cast<double>(generations.size())), *lowest, *highest };
    }

    // Adds a "boom" / "die-off" event when the protozoa count jumps by more than k_spike_delta,
    // unless the previous event was less than k_event_cooldown_frames ago.
    void record_spike_event(const float frame, const int previous_protozoa, const int current_protozoa)
    {
        const bool on_cooldown = !events.empty() && (frame - events.back().time) < k_event_cooldown_frames;
        const int  delta = std::abs(current_protozoa - previous_protozoa);
        if (on_cooldown || delta <= k_spike_delta)
            return;

        const bool die_off = current_protozoa < previous_protozoa;
        events.push_back({ frame,
            die_off ? "die-off (-" + std::to_string(delta) + ")" : "boom (+" + std::to_string(delta) + ")",
            die_off ? ImVec4{ 1.f, 0.3f, 0.3f, 1.f } : ImVec4{ 0.3f, 1.f, 0.5f, 1.f } });
    }

    // Drops the oldest k_evict_chunk samples from every series, and the events that predate them.
    void evict_oldest()
    {
        visit_series([](const char*, std::vector<float>& series)
            {
                population_history_detail::drop_oldest(series, k_evict_chunk);
            });

        if (time.empty())
            return;
        const float oldest = time.front();
        events.erase(std::remove_if(events.begin(), events.end(),
            [oldest](const PopulationEvent& e) { return e.time < oldest; }),
            events.end());
    }

    // Shortest text that round-trips the float. The default stream precision (6 digits)
    // would turn frame 1234567 into "1.23457e+06".
    static void write_float(std::ostream& out, const float value)
    {
        char text[32];
        const auto result = std::to_chars(text, text + sizeof text, value);
        out.write(text, result.ptr - text);
    }
};