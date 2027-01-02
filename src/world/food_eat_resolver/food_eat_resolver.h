/*
Food is indexed in a spatial grid. Worker jobs claim cell chunks dynamically and stage bites in
per-worker buffers; after the workers finish, bites are applied serially in cell order so the
first-claim behavior stays stable.
*/

#pragma once

#include "../../Utils/thread_pool.h" // Multithreadding
#include <algorithm>
#include <cmath>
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
	enum class CandidateSource : std::uint8_t
	{
		fresh_grid,
		cached_list
	};

	struct CandidatePathStats
	{
		std::uint64_t searches = 0;
		std::uint64_t ineligible_cells = 0;
		std::uint64_t eligible_searches = 0;
		std::uint64_t candidate_checks = 0;
		std::uint64_t invalid_or_inactive_food_ids = 0;
		std::uint64_t depleted_food = 0;
		std::uint64_t too_far = 0;
		std::uint64_t axis_aligned_rejections = 0;
		std::uint64_t below_min_force = 0;
		std::uint64_t bites_staged = 0;

		CandidatePathStats& operator+=(const CandidatePathStats& other)
		{
			searches += other.searches;
			ineligible_cells += other.ineligible_cells;
			eligible_searches += other.eligible_searches;
			candidate_checks += other.candidate_checks;
			invalid_or_inactive_food_ids += other.invalid_or_inactive_food_ids;
			depleted_food += other.depleted_food;
			too_far += other.too_far;
			axis_aligned_rejections += other.axis_aligned_rejections;
			below_min_force += other.below_min_force;
			bites_staged += other.bites_staged;
			return *this;
		}
	};

	struct alignas(64) WorkerStats
	{
		CandidatePathStats fresh;
		CandidatePathStats cached;
		std::uint64_t grid_candidate_ids = 0;
		std::uint64_t cached_ids_stored = 0;
		std::uint64_t cache_truncated_cells = 0;
		std::uint64_t cache_omitted_ids = 0;
		std::uint64_t max_grid_candidates_per_cell = 0;
	};

	std::atomic<uint32_t> next_work_{ 0 };
	unsigned thread_count_ = 0;
	std::vector<WorkerStats> worker_stats_;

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

	std::vector<BiteResolution> bite_resolutions_;
	std::vector<const Bite*> ordered_bites_;

	int  current_total_cells_ = 0;
	std::uint64_t food_grid_builds_ = 0;
	std::uint64_t food_grid_full_buckets_ = 0;
	std::uint64_t food_grid_dropped_ids_ = 0;
	std::uint64_t max_food_grid_drops_per_build_ = 0;
	std::uint64_t bites_applied_ = 0;
	std::uint64_t bites_skipped_no_take_ = 0;
	std::uint64_t bite_application_rejections_ = 0;

	// Shared by the threaded "fresh grid query" path and the single-threaded
// "cached candidates" path — the only place bite/collision logic lives.
	template <class FoodIdContainer>
	void resolve_bites_against_candidates(
		Cell* cell,
		Body* body,
		const FoodIdContainer& food_ids,
		int count,
		const std::uint32_t cell_order,
		const CandidateSource source,
		const unsigned worker_index,
		BiteResolution& resolution)
	{
		CandidatePathStats& totals = source == CandidateSource::fresh_grid
			? worker_stats_[worker_index].fresh
			: worker_stats_[worker_index].cached;
		CandidatePathStats stats;
		++stats.searches;
		if (!cell->can_eat())
		{
			++stats.ineligible_cells;
			totals += stats;
			return; // also skips all the distance math for digesting cells
		}
		++stats.eligible_searches;

		for (int i = 0; i < count; ++i)
		{
			++stats.candidate_checks;
			const int food_id = food_ids[i];
			Food* food = food_vector_->at(food_id);
			if (!food || !food->active || food->nutrients <= 0.f)
			{
				if (!food || !food->active)
					++stats.invalid_or_inactive_food_ids;
				else
					++stats.depleted_food;
				continue;
			}

			Body* food_body = body_vector_->at(food->body_id_);
			const float rel_rad = food_body->get_radius() + body->get_radius();
			const sf::Vector2f delta = food_body->get_pos() - body->get_pos();
			const float axis_limit = rel_rad + 1.f;
			if (std::abs(delta.x) >= axis_limit || std::abs(delta.y) >= axis_limit)
			{
				++stats.too_far;
				++stats.axis_aligned_rejections;
				continue;
			}

			const float dist_sq = delta.lengthSquared();
			if (dist_sq >= rel_rad * rel_rad + 1.f)
			{
				++stats.too_far;
				continue;
			}

			const float f = bite::force(cell->energy_fraction(),
				body->get_mass(),
				food_body->get_mass());

			if (f < CellSettings::bite_min_force)
			{
				++stats.below_min_force;
				continue; // too heavy or too weak: try the next candidate
			}

			resolution.add({
				.cell = cell,
				.food_id = static_cast<obj_idx>(food_id),
				.force = f,
				.cell_order = cell_order
			});
			++stats.bites_staged;
			break;
		}
		totals += stats;
	}

public:
	FoodEatResolver(
		o_vector<Food>* food_vector, o_vector<Body>* body_vector, o_vector<Cell>* cell_vector,
		unsigned thread_count, unsigned reserve_per_thread, sf::FloatRect world_bounds)
		: thread_count_(thread_count), worker_stats_(thread_count),
		food_vector_(food_vector), body_vector_(body_vector), cell_vector_(cell_vector),
		spatial_grid_(cells_x, cells_y, cell_max_capacity, world_bounds.size.x, world_bounds.size.y),
		world_bounds_(world_bounds), thread_pool_(thread_count), quick_collision_thread_pool_(thread_count)
	{
		if (thread_count_ == 0)
			throw std::invalid_argument("FoodEatResolver requires at least one thread");

		init_bite_resolutions(reserve_per_thread);
		init_jobs();
	}

	~FoodEatResolver()
	{
		CandidatePathStats fresh;
		CandidatePathStats cached;
		std::uint64_t grid_candidate_ids = 0;
		std::uint64_t cached_ids_stored = 0;
		std::uint64_t cache_truncated_cells = 0;
		std::uint64_t cache_omitted_ids = 0;
		std::uint64_t max_grid_candidates_per_cell = 0;
		for (const WorkerStats& stats : worker_stats_)
		{
			fresh += stats.fresh;
			cached += stats.cached;
			grid_candidate_ids += stats.grid_candidate_ids;
			cached_ids_stored += stats.cached_ids_stored;
			cache_truncated_cells += stats.cache_truncated_cells;
			cache_omitted_ids += stats.cache_omitted_ids;
			max_grid_candidates_per_cell = std::max(
				max_grid_candidates_per_cell, stats.max_grid_candidates_per_cell);
		}

		const auto average_checks = [](const CandidatePathStats& stats) {
			return stats.eligible_searches > 0
				? static_cast<double>(stats.candidate_checks) / static_cast<double>(stats.eligible_searches)
				: 0.0;
		};
		std::cout << "[food diagnostics] fresh searches=" << fresh.searches
			<< ", ineligible_cells=" << fresh.ineligible_cells
			<< ", eligible_searches=" << fresh.eligible_searches
			<< ", candidate_checks=" << fresh.candidate_checks
			<< ", avg_checks_per_eligible_search=" << average_checks(fresh)
			<< ", invalid_or_inactive_food_ids=" << fresh.invalid_or_inactive_food_ids
			<< ", depleted_food=" << fresh.depleted_food
			<< ", too_far=" << fresh.too_far
			<< ", axis_aligned_rejections=" << fresh.axis_aligned_rejections
			<< ", below_min_force=" << fresh.below_min_force
			<< ", bites_staged=" << fresh.bites_staged << '\n'
			<< "[food diagnostics] cached searches=" << cached.searches
			<< ", ineligible_cells=" << cached.ineligible_cells
			<< ", eligible_searches=" << cached.eligible_searches
			<< ", candidate_checks=" << cached.candidate_checks
			<< ", avg_checks_per_eligible_search=" << average_checks(cached)
			<< ", invalid_or_inactive_food_ids=" << cached.invalid_or_inactive_food_ids
			<< ", depleted_food=" << cached.depleted_food
			<< ", too_far=" << cached.too_far
			<< ", axis_aligned_rejections=" << cached.axis_aligned_rejections
			<< ", below_min_force=" << cached.below_min_force
			<< ", bites_staged=" << cached.bites_staged << '\n'
			<< "[food diagnostics] grid_builds=" << food_grid_builds_
			<< ", full_buckets_across_builds=" << food_grid_full_buckets_
			<< ", dropped_food_ids=" << food_grid_dropped_ids_
			<< ", max_dropped_per_build=" << max_food_grid_drops_per_build_
			<< ", grid_candidate_ids=" << grid_candidate_ids
			<< ", cached_ids_stored=" << cached_ids_stored
			<< ", cache_truncated_cells=" << cache_truncated_cells
			<< ", cache_omitted_ids=" << cache_omitted_ids
			<< ", max_grid_candidates_per_cell=" << max_grid_candidates_per_cell << '\n'
			<< "[food diagnostics] bites_applied=" << bites_applied_
			<< ", skipped_no_take=" << bites_skipped_no_take_
			<< ", rejected_by_cell=" << bite_application_rejections_ << '\n';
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
					detect_bite_for_cell(
						cell, body_vector_->at(cell->body_id_), k, static_cast<unsigned>(t), bite_resolutions_[t]);
					});
				});

			quick_collision_jobs_.emplace_back([this, t] {
				drain(next_work_, (uint32_t)current_total_cells_, 128, [&](uint32_t k) {
					Cell* cell = cell_vector_->at(cell_vector_->occupied_list[k]);
					if (cell->nearby_food_ids_size_ == 0) return;
					resolve_bites_against_candidates(cell, body_vector_->at(cell->body_id_),
						cell->nearby_food_ids_, cell->nearby_food_ids_size_, k,
						CandidateSource::cached_list, static_cast<unsigned>(t), bite_resolutions_[t]);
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
		++food_grid_builds_;
		food_grid_full_buckets_ += spatial_grid_.full_buckets;
		food_grid_dropped_ids_ += spatial_grid_.dropped_objects;
		max_food_grid_drops_per_build_ = std::max(
			max_food_grid_drops_per_build_, spatial_grid_.dropped_objects);
	}

	// This function will detect if any cells are overlapping with food, and if so, it will add the food id to the bite resolution for that cell
	void food_bite_detection()
	{
		clear_bite_resolutions();
		next_work_.store(0, std::memory_order_relaxed);
		thread_pool_.run_and_wait();
	}
	

	void detect_bite_for_cell(
		Cell* cell, Body* body, const std::uint32_t cell_order,
		const unsigned worker_index, BiteResolution& resolution)
	{
		const sf::Vector2f pos = body->get_pos();
		cell->nearby_food_ids_size_ = 0;

		tl_nearby_ids_.count = 0;
		spatial_grid_.find(pos.x, pos.y, &tl_nearby_ids_);
		WorkerStats& worker_stats = worker_stats_[worker_index];
		const int grid_candidate_count = tl_nearby_ids_.count;
		worker_stats.grid_candidate_ids += static_cast<std::uint64_t>(grid_candidate_count);
		worker_stats.max_grid_candidates_per_cell = std::max(
			worker_stats.max_grid_candidates_per_cell, static_cast<std::uint64_t>(grid_candidate_count));

		const int cache_capacity = (int)cell->nearby_food_ids_.size();
		const int cached_count = std::min(grid_candidate_count, cache_capacity);
		worker_stats.cached_ids_stored += static_cast<std::uint64_t>(cached_count);
		if (grid_candidate_count > cache_capacity)
		{
			++worker_stats.cache_truncated_cells;
			worker_stats.cache_omitted_ids += static_cast<std::uint64_t>(grid_candidate_count - cache_capacity);
		}
		for (int i = 0; i < cached_count; ++i)
		{
			cell->nearby_food_ids_[cell->nearby_food_ids_size_++] = tl_nearby_ids_[i];
		}

		resolve_bites_against_candidates(
			cell, body, tl_nearby_ids_, grid_candidate_count, cell_order,
			CandidateSource::fresh_grid, worker_index, resolution);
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
			{
				++bites_skipped_no_take_;
				continue;
			}

			if (bite->cell->eat(take))      // re-checks digestion; first claimant wins
			{
				food->nutrients -= take;
				++bites_applied_;
			}
			else
				++bite_application_rejections_;
		}
	}
};