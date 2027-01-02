/*
Food is indexed in a spatial grid. Worker jobs claim cell chunks dynamically and stage bites in
per-worker buffers; after the workers finish, bites are applied serially in cell order so the
first-claim behavior stays stable.
*/

#pragma once

#include "../../Utils/thread_pool.h" // Multithreadding
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <entities/body/body.h>
#include <entities/cell/cell.h>
#include <entities/cell/cell_settings.h>
#include <entities/food/food.h>
#include <functional>
#include <iostream>
#include <limits>
#include <SFML/Graphics/Rect.hpp>
#include <stdexcept>
#include <Utils/o_vec/o_vector.hpp>
#include <Utils/spatial_grid/fixed_span.h>
#include <Utils/spatial_grid/simple_spatial_grid.h>
#include <vector>

#include "bite_resolution.h"
#include "food_resolution_settings.h"

inline static thread_local FixedSpan<uint32_t> tl_nearby_ids_{ 100 };

class FoodEatResolver : private FoodResolutionSettings
{
	struct WorkerTiming
	{
		std::uint64_t fresh_cells = 0;
		std::uint64_t fresh_worker_ns = 0;
		std::uint64_t cached_cells = 0;
		std::uint64_t cached_worker_ns = 0;
		std::uint64_t grid_queries = 0;
		std::uint64_t grid_sampled_ns = 0;
		std::uint64_t query_candidates = 0;
		std::uint64_t query_dropped_candidates = 0;
		std::uint64_t grid_query_count = 0;
		std::uint64_t max_query_candidates = 0;
		std::uint64_t cached_candidate_ids = 0;
		std::uint64_t cache_truncations = 0;
		std::uint64_t cache_dropped_candidates = 0;
		std::uint64_t candidate_calls = 0;
		std::uint64_t candidate_samples = 0;
		std::uint64_t candidate_sampled_ns = 0;
		std::uint64_t sampled_candidates = 0;
	};

	std::atomic<uint32_t> next_work_{ 0 };
	unsigned thread_count_ = 0;

	static constexpr std::uint64_t timing_sample_interval_ = 64;

	template <class F>
	static void drain(std::atomic<uint32_t>& counter, uint32_t total, uint32_t batch, F&& fn)
	{
		for (;;)
		{
			const uint32_t s = counter.fetch_add(batch, std::memory_order_relaxed);
			if (s >= total) return;
			const uint32_t e = std::min(s + batch, total);
			for (uint32_t i = s; i < e; ++i) fn(i);
		}
	}

	// pointers to the food and cell vectors
	o_vector<Food>* food_vector_ = nullptr;
	o_vector<Body>* body_vector_ = nullptr;
	o_vector<Cell>* cell_vector_ = nullptr;

	SimpleSpatialGrid spatial_grid_; // The grid used for food resolution

	sf::FloatRect world_bounds_; // The bounds of the world, used to determine if a cell is in bounds

	// Multithreadding
	std::vector<std::function<void()>> detection_jobs_;
	BarrierThreadPool thread_pool_;

	BarrierThreadPool quick_collision_thread_pool_;
	std::vector<std::function<void()>> quick_collision_jobs_;

	std::vector<WorkerTiming> worker_timings_;
	std::uint64_t grid_build_ns_ = 0;
	std::uint64_t grid_builds_ = 0;
	std::uint64_t grid_inserted_objects_ = 0;
	std::uint64_t grid_dropped_objects_ = 0;
	std::uint64_t grid_occupied_buckets_ = 0;
	std::uint64_t grid_full_buckets_ = 0;
	std::uint8_t grid_max_occupancy_ = 0;
	std::uint64_t fresh_dispatch_ns_ = 0;
	std::uint64_t fresh_dispatches_ = 0;
	std::uint64_t cached_dispatch_ns_ = 0;
	std::uint64_t cached_dispatches_ = 0;
	std::uint32_t last_grid_build_tick_ = 0;
	std::uint64_t rebuild_interval_sum_ = 0;
	std::uint32_t rebuild_interval_min_ = 0;
	std::uint32_t rebuild_interval_max_ = 0;
	std::uint64_t bite_resolution_ns_ = 0;
	std::uint64_t bite_resolution_calls_ = 0;
	std::uint64_t bites_staged_ = 0;
	std::uint64_t bites_applied_ = 0;

	std::vector<BiteResolution> bite_resolutions_;
	std::vector<const Bite*> ordered_bites_;

	int  current_total_cells_ = 0;

	// Shared by the threaded "fresh grid query" path and the single-threaded
// "cached candidates" path — the only place bite/collision logic lives.
	template <class FoodIdContainer>
	void resolve_bites_against_candidates(
		Cell* cell,
		Body* body,
		const FoodIdContainer& food_ids,
		int count,
		const std::uint32_t cell_order,
		BiteResolution& resolution,
		const unsigned worker_index)
	{
		if (!cell->can_eat())
			return; // also skips all the distance math for digesting cells

		WorkerTiming& timing = worker_timings_[worker_index];
		const bool sample = (++timing.candidate_calls % timing_sample_interval_) == 0;
		const auto start = sample ? std::chrono::steady_clock::now() : std::chrono::steady_clock::time_point{};
		std::uint64_t sampled_candidates = 0;

		for (int i = 0; i < count; ++i)
		{
			if (sample)
				++sampled_candidates;

			const int food_id = food_ids[i];
			Food* food = food_vector_->at(food_id);
			if (!food || !food->active || food->nutrients <= 0.f)
				continue;

			Body* food_body = body_vector_->at(food->body_id_);
			const float rel_rad = food_body->get_radius() + body->get_radius();
			const float dist_sq = (food_body->get_pos() - body->get_pos()).lengthSquared();

			if (dist_sq >= rel_rad * rel_rad + 1.f)
				continue;

			const float f = bite::force(cell->energy_fraction(),
				body->get_mass(),
				food_body->get_mass());

			if (f < CellSettings::bite_min_force)
				continue; // too heavy or too weak: try the next candidate

			resolution.add({
				.cell = cell,
				.food_id = static_cast<obj_idx>(food_id),
				.force = f,
				.cell_order = cell_order
			});
			break;
		}

		if (sample)
		{
			timing.candidate_sampled_ns += static_cast<std::uint64_t>(
				std::chrono::duration_cast<std::chrono::nanoseconds>(
					std::chrono::steady_clock::now() - start).count());
			++timing.candidate_samples;
			timing.sampled_candidates += sampled_candidates;
		}
	}

public:
	FoodEatResolver(
		o_vector<Food>* food_vector, o_vector<Body>* body_vector, o_vector<Cell>* cell_vector,
		unsigned thread_count, unsigned reserve_per_thread, sf::FloatRect world_bounds)
		: thread_count_(thread_count), food_vector_(food_vector), body_vector_(body_vector), cell_vector_(cell_vector),
		spatial_grid_(cells_x, cells_y, cell_max_capacity, world_bounds.size.x, world_bounds.size.y),
		world_bounds_(world_bounds), thread_pool_(thread_count), quick_collision_thread_pool_(thread_count),
		worker_timings_(thread_count)
	{
		if (thread_count_ == 0)
			throw std::invalid_argument("FoodEatResolver requires at least one thread");

		init_bite_resolutions(reserve_per_thread);
		init_jobs();
	}

	~FoodEatResolver()
	{
		std::uint64_t grid_samples = 0;
		std::uint64_t grid_sampled_ns = 0;
		std::uint64_t candidate_samples = 0;
		std::uint64_t candidate_sampled_ns = 0;
		std::uint64_t sampled_candidates = 0;
		std::uint64_t fresh_cells = 0;
		std::uint64_t fresh_worker_ns = 0;
		std::uint64_t cached_cells = 0;
		std::uint64_t cached_worker_ns = 0;
		std::uint64_t query_candidates = 0;
		std::uint64_t query_dropped_candidates = 0;
		std::uint64_t grid_query_count = 0;
		std::uint64_t max_query_candidates = 0;
		std::uint64_t cached_candidate_ids = 0;
		std::uint64_t cache_truncations = 0;
		std::uint64_t cache_dropped_candidates = 0;
		std::uint64_t fresh_cells_min = std::numeric_limits<std::uint64_t>::max();
		std::uint64_t fresh_cells_max = 0;
		std::uint64_t fresh_worker_ns_min = std::numeric_limits<std::uint64_t>::max();
		std::uint64_t fresh_worker_ns_max = 0;
		std::uint64_t cached_cells_min = std::numeric_limits<std::uint64_t>::max();
		std::uint64_t cached_cells_max = 0;
		std::uint64_t cached_worker_ns_min = std::numeric_limits<std::uint64_t>::max();
		std::uint64_t cached_worker_ns_max = 0;
		for (const WorkerTiming& timing : worker_timings_)
		{
			grid_samples += timing.grid_queries / timing_sample_interval_;
			grid_sampled_ns += timing.grid_sampled_ns;
			candidate_samples += timing.candidate_samples;
			candidate_sampled_ns += timing.candidate_sampled_ns;
			sampled_candidates += timing.sampled_candidates;
			fresh_cells += timing.fresh_cells;
			fresh_worker_ns += timing.fresh_worker_ns;
			cached_cells += timing.cached_cells;
			cached_worker_ns += timing.cached_worker_ns;
			query_candidates += timing.query_candidates;
			query_dropped_candidates += timing.query_dropped_candidates;
			grid_query_count += timing.grid_queries;
			max_query_candidates = std::max(max_query_candidates, timing.max_query_candidates);
			cached_candidate_ids += timing.cached_candidate_ids;
			cache_truncations += timing.cache_truncations;
			cache_dropped_candidates += timing.cache_dropped_candidates;
			fresh_cells_min = std::min(fresh_cells_min, timing.fresh_cells);
			fresh_cells_max = std::max(fresh_cells_max, timing.fresh_cells);
			fresh_worker_ns_min = std::min(fresh_worker_ns_min, timing.fresh_worker_ns);
			fresh_worker_ns_max = std::max(fresh_worker_ns_max, timing.fresh_worker_ns);
			cached_cells_min = std::min(cached_cells_min, timing.cached_cells);
			cached_cells_max = std::max(cached_cells_max, timing.cached_cells);
			cached_worker_ns_min = std::min(cached_worker_ns_min, timing.cached_worker_ns);
			cached_worker_ns_max = std::max(cached_worker_ns_max, timing.cached_worker_ns);
		}
		if (fresh_cells_min == std::numeric_limits<std::uint64_t>::max())
		{
			fresh_cells_min = 0;
			fresh_worker_ns_min = 0;
		}
		if (cached_cells_min == std::numeric_limits<std::uint64_t>::max())
		{
			cached_cells_min = 0;
			cached_worker_ns_min = 0;
		}

		const double estimated_grid_ms =
			static_cast<double>(grid_sampled_ns) * timing_sample_interval_ / 1'000'000.0;
		const double estimated_candidate_ms =
			static_cast<double>(candidate_sampled_ns) * timing_sample_interval_ / 1'000'000.0;
		const std::uint64_t estimated_candidates = sampled_candidates * timing_sample_interval_;
		const double fresh_worker_ms = static_cast<double>(fresh_worker_ns) / 1'000'000.0;
		const double cached_worker_ms = static_cast<double>(cached_worker_ns) / 1'000'000.0;
		const double bite_resolution_ms = static_cast<double>(bite_resolution_ns_) / 1'000'000.0;
		const double grid_build_ms = static_cast<double>(grid_build_ns_) / 1'000'000.0;
		const double avg_occupied_bucket_load = grid_occupied_buckets_ > 0
			? static_cast<double>(grid_inserted_objects_) / grid_occupied_buckets_
			: 0.0;
		const std::uint64_t total_query_candidates = query_candidates + query_dropped_candidates;
		const double avg_rebuild_interval = grid_builds_ > 1
			? static_cast<double>(rebuild_interval_sum_) / static_cast<double>(grid_builds_ - 1)
			: 0.0;

		std::cout << "[food profiling] grid build: " << grid_builds_ << " builds, " << grid_build_ms
			<< " ms, inserted=" << grid_inserted_objects_ << ", dropped=" << grid_dropped_objects_
			<< ", occupied_buckets=" << grid_occupied_buckets_ << ", avg_occupancy="
			<< avg_occupied_bucket_load << ", full_buckets=" << grid_full_buckets_ << ", max_occupancy="
			<< static_cast<unsigned>(grid_max_occupancy_) << '\n'
			<< "[food profiling] grid refresh interval: avg=" << avg_rebuild_interval
			<< " ticks, min=" << rebuild_interval_min_ << ", max=" << rebuild_interval_max_ << '\n'
			<< "[food profiling] grid lookup: " << grid_samples << " samples, estimated "
			<< estimated_grid_ms << " ms, queries=" << grid_query_count
			<< ", candidates=" << query_candidates
			<< ", avg_candidates_per_query="
			<< (grid_query_count > 0 ? static_cast<double>(total_query_candidates) / grid_query_count : 0.0)
			<< ", max_candidates=" << max_query_candidates
			<< ", span_drops=" << query_dropped_candidates << '\n'
			<< "[food profiling] food cache: truncations=" << cache_truncations
			<< ", omitted_candidates=" << cache_dropped_candidates << '\n'
			<< "[food profiling] candidate checks: " << candidate_samples << " samples, estimated "
			<< estimated_candidate_ms << " ms and " << estimated_candidates << " candidates total\n"
			<< "[food profiling] worker work: fresh_cells=" << fresh_cells << " (min/max per worker "
			<< fresh_cells_min << "/" << fresh_cells_max << "), worker_ms_sum=" << fresh_worker_ms
			<< " (min/max " << static_cast<double>(fresh_worker_ns_min) / 1'000'000.0 << "/"
			<< static_cast<double>(fresh_worker_ns_max) / 1'000'000.0 << "); cached_cells=" << cached_cells
			<< " (min/max per worker " << cached_cells_min << "/" << cached_cells_max
			<< "), cached_candidate_ids=" << cached_candidate_ids << ", worker_ms_sum="
			<< cached_worker_ms << " (min/max " << static_cast<double>(cached_worker_ns_min) / 1'000'000.0
			<< "/" << static_cast<double>(cached_worker_ns_max) / 1'000'000.0 << ")\n"
			<< "[food profiling] dispatch waits: fresh=" << fresh_dispatches_ << " calls, "
			<< static_cast<double>(fresh_dispatch_ns_) / 1'000'000.0 << " ms; cached="
			<< cached_dispatches_ << " calls, "
			<< static_cast<double>(cached_dispatch_ns_) / 1'000'000.0 << " ms\n"
			<< "[food profiling] bite application: " << bite_resolution_calls_ << " calls, staged="
			<< bites_staged_ << ", applied=" << bites_applied_ << ", " << bite_resolution_ms
			<< " ms total\n";
	}

	void resolve(const int iterations)
	{
		constexpr int food_resolution_interval = 30; // how often to resolve food bites, in iterations
		if (iterations % food_resolution_interval != 0)
		{
			resolve_existing_detections();
			return;
		}

		if (last_grid_build_tick_ != 0)
		{
			const std::uint32_t interval = static_cast<std::uint32_t>(iterations) - last_grid_build_tick_;
			rebuild_interval_sum_ += interval;
			rebuild_interval_min_ = rebuild_interval_min_ == 0 ? interval : std::min(rebuild_interval_min_, interval);
			rebuild_interval_max_ = std::max(rebuild_interval_max_, interval);
		}
		last_grid_build_tick_ = static_cast<std::uint32_t>(iterations);

		add_food_to_grid();

		current_total_cells_ = cell_vector_->occupied_count;
		if (current_total_cells_ == 0)
			return;   // nothing to detect or resolve — skip the pool entirely

		food_bite_detection();
		food_bite_resolution();
	}



	// Fetching Functions
	SimpleSpatialGrid& get_spatial_grid() { return spatial_grid_; }


private:
	void init_jobs()
	{
		for (int t = 0; t < (int)thread_count_; ++t)
		{
			detection_jobs_.emplace_back([this, t] {
				WorkerTiming& timing = worker_timings_[t];
				const auto start = std::chrono::steady_clock::now();
				drain(next_work_, (uint32_t)current_total_cells_, 64, [&](uint32_t k) {
					++timing.fresh_cells;
					Cell* cell = cell_vector_->at(cell_vector_->occupied_list[k]);
					detect_bite_for_cell(cell, body_vector_->at(cell->body_id_), k, bite_resolutions_[t], t);
					});
				timing.fresh_worker_ns += static_cast<std::uint64_t>(
					std::chrono::duration_cast<std::chrono::nanoseconds>(
						std::chrono::steady_clock::now() - start).count());
				});

			quick_collision_jobs_.emplace_back([this, t] {
				WorkerTiming& timing = worker_timings_[t];
				const auto start = std::chrono::steady_clock::now();
				drain(next_work_, (uint32_t)current_total_cells_, 128, [&](uint32_t k) {
					++timing.cached_cells;
					Cell* cell = cell_vector_->at(cell_vector_->occupied_list[k]);
					timing.cached_candidate_ids += cell->nearby_food_ids_size_;
					if (cell->nearby_food_ids_size_ == 0) return;
					resolve_bites_against_candidates(cell, body_vector_->at(cell->body_id_),
						cell->nearby_food_ids_, cell->nearby_food_ids_size_, k, bite_resolutions_[t], t);
					});
				timing.cached_worker_ns += static_cast<std::uint64_t>(
					std::chrono::duration_cast<std::chrono::nanoseconds>(
						std::chrono::steady_clock::now() - start).count());
				});
		}
		thread_pool_.set_jobs(detection_jobs_);
		quick_collision_thread_pool_.set_jobs(quick_collision_jobs_);
	}

	void init_bite_resolutions(int reserve_per_thread)
	{
		bite_resolutions_.resize(thread_count_, BiteResolution(reserve_per_thread));
		ordered_bites_.reserve(static_cast<std::size_t>(reserve_per_thread) * thread_count_);
	}


	void clear_bite_resolutions()
	{
		for (auto& br : bite_resolutions_)
			br.clear();
	}

	// This function will add all the food to the spatial grid, so that we can easily find nearby food for each cell
	void add_food_to_grid()
	{
		const auto start = std::chrono::steady_clock::now();
		spatial_grid_.clear();
		for (Food* food : *food_vector_)
		{
			Body* body = body_vector_->at(food->body_id_);
			const sf::Vector2f pos = body->get_pos();
			spatial_grid_.add_object(pos.x, pos.y, food->id_);
		}
		grid_build_ns_ += static_cast<std::uint64_t>(
			std::chrono::duration_cast<std::chrono::nanoseconds>(
				std::chrono::steady_clock::now() - start).count());
		++grid_builds_;
		const auto& stats = spatial_grid_.build_stats;
		grid_inserted_objects_ += stats.inserted_objects;
		grid_dropped_objects_ += stats.dropped_objects;
		grid_occupied_buckets_ += stats.occupied_buckets;
		grid_full_buckets_ += stats.full_buckets;
		grid_max_occupancy_ = std::max(grid_max_occupancy_, stats.max_occupancy);
	}

	// This function will detect if any cells are overlapping with food, and if so, it will add the food id to the bite resolution for that cell
	void food_bite_detection()
	{
		clear_bite_resolutions();
		next_work_.store(0, std::memory_order_relaxed);
		const auto start = std::chrono::steady_clock::now();
		thread_pool_.run_and_wait();
		fresh_dispatch_ns_ += static_cast<std::uint64_t>(
			std::chrono::duration_cast<std::chrono::nanoseconds>(
				std::chrono::steady_clock::now() - start).count());
		++fresh_dispatches_;
	}
	

	void detect_bite_for_cell(
		Cell* cell, Body* body, const std::uint32_t cell_order, BiteResolution& resolution, const unsigned worker_index)
	{
		const sf::Vector2f pos = body->get_pos();
		cell->nearby_food_ids_size_ = 0;

		tl_nearby_ids_.count = 0;
		WorkerTiming& timing = worker_timings_[worker_index];
		const bool sample_grid = (++timing.grid_queries % timing_sample_interval_) == 0;
		const auto grid_start = sample_grid
			? std::chrono::steady_clock::now()
			: std::chrono::steady_clock::time_point{};
		spatial_grid_.find(pos.x, pos.y, &tl_nearby_ids_);
		++timing.grid_query_count;
		timing.query_candidates += tl_nearby_ids_.count;
		timing.query_dropped_candidates += tl_nearby_ids_.dropped_count;
		timing.max_query_candidates = std::max<std::uint64_t>(
			timing.max_query_candidates,
			static_cast<std::uint64_t>(tl_nearby_ids_.count) + tl_nearby_ids_.dropped_count);
		if (tl_nearby_ids_.count > static_cast<int>(cell->nearby_food_ids_.size()))
		{
			++timing.cache_truncations;
			timing.cache_dropped_candidates +=
				static_cast<std::uint64_t>(tl_nearby_ids_.count) - cell->nearby_food_ids_.size();
		}
		if (sample_grid)
		{
			timing.grid_sampled_ns += static_cast<std::uint64_t>(
				std::chrono::duration_cast<std::chrono::nanoseconds>(
					std::chrono::steady_clock::now() - grid_start).count());
		}

		const int cache_capacity = (int)cell->nearby_food_ids_.size();
		for (int i = 0; i < tl_nearby_ids_.count && i < cache_capacity; ++i)
		{

			cell->nearby_food_ids_[cell->nearby_food_ids_size_++] = tl_nearby_ids_[i];
		}

		resolve_bites_against_candidates(
			cell, body, tl_nearby_ids_, tl_nearby_ids_.count, cell_order, resolution, worker_index);
	}

	void resolve_existing_detections()
	{
		clear_bite_resolutions();

		current_total_cells_ = cell_vector_->occupied_count;
		if (current_total_cells_ == 0)
			return;

		next_work_.store(0, std::memory_order_relaxed);
		const auto start = std::chrono::steady_clock::now();
		quick_collision_thread_pool_.run_and_wait();
		cached_dispatch_ns_ += static_cast<std::uint64_t>(
			std::chrono::duration_cast<std::chrono::nanoseconds>(
				std::chrono::steady_clock::now() - start).count());
		++cached_dispatches_;

		food_bite_resolution();
	}

	// This function will resolve the bites, by taking the appropriate amount of nutrients from the food and adding it to the cell
	void food_bite_resolution()
	{
		const auto start = std::chrono::steady_clock::now();
		ordered_bites_.clear();
		for (BiteResolution& br : bite_resolutions_)
		{
			for (const Bite& bite : br)
				ordered_bites_.push_back(&bite);
		}

		// Dynamic scheduling changes worker-buffer order; preserve first-claim behavior by cell order.
		std::sort(ordered_bites_.begin(), ordered_bites_.end(),
			[](const Bite* a, const Bite* b) { return a->cell_order < b->cell_order; });

		for (const Bite* bite : ordered_bites_)
		{
			Food* food = food_vector_->at(bite->food_id);
			const float take = std::min({ CellSettings::bite_amount * bite->force,
						  food->nutrients,
						  bite->cell->max_nutrients - bite->cell->nutrients_ });
			if (take <= 0.f)
				continue;

			if (bite->cell->eat(take))      // re-checks digestion; first claimant wins
			{
				food->nutrients -= take;
				++bites_applied_;
			}
		}

		bites_staged_ += ordered_bites_.size();
		bite_resolution_ns_ += static_cast<std::uint64_t>(
			std::chrono::duration_cast<std::chrono::nanoseconds>(
				std::chrono::steady_clock::now() - start).count());
		++bite_resolution_calls_;
	}
};