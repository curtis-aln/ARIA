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
		std::uint64_t grid_queries = 0;
		std::uint64_t grid_sampled_ns = 0;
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
	std::uint64_t bite_resolution_ns_ = 0;
	std::uint64_t bite_resolution_calls_ = 0;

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
		for (const WorkerTiming& timing : worker_timings_)
		{
			grid_samples += timing.grid_queries / timing_sample_interval_;
			grid_sampled_ns += timing.grid_sampled_ns;
			candidate_samples += timing.candidate_samples;
			candidate_sampled_ns += timing.candidate_sampled_ns;
			sampled_candidates += timing.sampled_candidates;
		}

		const double estimated_grid_ms =
			static_cast<double>(grid_sampled_ns) * timing_sample_interval_ / 1'000'000.0;
		const double estimated_candidate_ms =
			static_cast<double>(candidate_sampled_ns) * timing_sample_interval_ / 1'000'000.0;
		const std::uint64_t estimated_candidates = sampled_candidates * timing_sample_interval_;
		const double bite_resolution_ms = static_cast<double>(bite_resolution_ns_) / 1'000'000.0;

		std::cout << "[food profiling] grid lookup: " << grid_samples << " samples, estimated "
			<< estimated_grid_ms << " ms total\n"
			<< "[food profiling] candidate checks: " << candidate_samples << " samples, estimated "
			<< estimated_candidate_ms << " ms and " << estimated_candidates << " candidates total\n"
			<< "[food profiling] bite application: " << bite_resolution_calls_ << " calls, "
			<< bite_resolution_ms << " ms total\n";
	}

	void resolve(const int iterations)
	{
		constexpr int food_resolution_interval = 30; // how often to resolve food bites, in iterations
		if (iterations % food_resolution_interval != 0)
		{
			resolve_existing_detections();
			return;
		}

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
				drain(next_work_, (uint32_t)current_total_cells_, 64, [&](uint32_t k) {
					Cell* cell = cell_vector_->at(cell_vector_->occupied_list[k]);
					detect_bite_for_cell(cell, body_vector_->at(cell->body_id_), k, bite_resolutions_[t], t);
					});
				});

			quick_collision_jobs_.emplace_back([this, t] {
				drain(next_work_, (uint32_t)current_total_cells_, 128, [&](uint32_t k) {
					Cell* cell = cell_vector_->at(cell_vector_->occupied_list[k]);
					if (cell->nearby_food_ids_size_ == 0) return;
					resolve_bites_against_candidates(cell, body_vector_->at(cell->body_id_),
						cell->nearby_food_ids_, cell->nearby_food_ids_size_, k, bite_resolutions_[t], t);
					});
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
		spatial_grid_.clear();
		for (Food* food : *food_vector_)
		{
			Body* body = body_vector_->at(food->body_id_);
			const sf::Vector2f pos = body->get_pos();
			spatial_grid_.add_object(pos.x, pos.y, food->id_);
		}
	}

	// This function will detect if any cells are overlapping with food, and if so, it will add the food id to the bite resolution for that cell
	void food_bite_detection()
	{
		clear_bite_resolutions();
		next_work_.store(0, std::memory_order_relaxed);
		thread_pool_.run_and_wait();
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
		quick_collision_thread_pool_.run_and_wait();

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
				food->nutrients -= take;
		}

		bite_resolution_ns_ += static_cast<std::uint64_t>(
			std::chrono::duration_cast<std::chrono::nanoseconds>(
				std::chrono::steady_clock::now() - start).count());
		++bite_resolution_calls_;
	}
};