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
#include <Utils/spatial_grid/simple_spatial_grid.h>
#include <vector>

#include "bite_resolution.h"
#include "food_resolution_settings.h"

inline static thread_local std::vector<obj_idx> tl_nearby_ids_{};

class FoodEatResolver : private FoodResolutionSettings
{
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
		CandidatePathStats candidates;
		std::uint64_t grid_candidate_ids = 0;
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

	// Multithreadding
	std::vector<std::function<void()>> detection_jobs_;
	BarrierThreadPool thread_pool_;

	std::vector<BiteResolution> bite_resolutions_;
	std::vector<const Bite*> ordered_bites_;

	int  current_total_cells_ = 0;
	float max_food_radius_ = 0.f;
	std::uint64_t food_grid_builds_ = 0;
	std::uint64_t food_grid_full_buckets_ = 0;
	std::uint64_t food_grid_dropped_ids_ = 0;
	std::uint64_t food_grid_overflow_ids_ = 0;
	std::uint64_t bites_applied_ = 0;
	std::uint64_t bites_skipped_no_take_ = 0;
	std::uint64_t bite_application_rejections_ = 0;

	void resolve_bites_against_candidates(
		Cell* cell,
		Body* body,
		const std::vector<obj_idx>& food_ids,
		int count,
		const std::uint32_t cell_order,
		const unsigned worker_index,
		BiteResolution& resolution)
	{
		CandidatePathStats& totals = worker_stats_[worker_index].candidates;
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
		spatial_grid_(cells_x, cells_y, cell_max_capacity, world_bounds.size.x, world_bounds.size.y, true),
		thread_pool_(thread_count)
	{
		if (thread_count_ == 0)
			throw std::invalid_argument("FoodEatResolver requires at least one thread");

		init_bite_resolutions(reserve_per_thread);
		init_jobs();
	}

	~FoodEatResolver()
	{
		CandidatePathStats candidates;
		std::uint64_t grid_candidate_ids = 0;
		std::uint64_t max_grid_candidates_per_cell = 0;
		for (const WorkerStats& stats : worker_stats_)
		{
			candidates += stats.candidates;
			grid_candidate_ids += stats.grid_candidate_ids;
			max_grid_candidates_per_cell = std::max(
				max_grid_candidates_per_cell, stats.max_grid_candidates_per_cell);
		}

		const auto average_checks = [](const CandidatePathStats& stats) {
			return stats.eligible_searches > 0
				? static_cast<double>(stats.candidate_checks) / static_cast<double>(stats.eligible_searches)
				: 0.0;
		};
		std::cout << "[food diagnostics] searches=" << candidates.searches
			<< ", ineligible_cells=" << candidates.ineligible_cells
			<< ", eligible_searches=" << candidates.eligible_searches
			<< ", candidate_checks=" << candidates.candidate_checks
			<< ", avg_checks_per_eligible_search=" << average_checks(candidates)
			<< ", invalid_or_inactive_food_ids=" << candidates.invalid_or_inactive_food_ids
			<< ", depleted_food=" << candidates.depleted_food
			<< ", too_far=" << candidates.too_far
			<< ", axis_aligned_rejections=" << candidates.axis_aligned_rejections
			<< ", below_min_force=" << candidates.below_min_force
			<< ", bites_staged=" << candidates.bites_staged << '\n'
			<< "[food diagnostics] grid_builds=" << food_grid_builds_
			<< ", full_buckets_across_builds=" << food_grid_full_buckets_
			<< ", dropped_food_ids=" << food_grid_dropped_ids_
			<< ", overflow_food_ids=" << food_grid_overflow_ids_
			<< ", grid_candidate_ids=" << grid_candidate_ids
			<< ", max_grid_candidates_per_cell=" << max_grid_candidates_per_cell << '\n'
			<< "[food diagnostics] bites_applied=" << bites_applied_
			<< ", skipped_no_take=" << bites_skipped_no_take_
			<< ", rejected_by_cell=" << bite_application_rejections_ << '\n';
	}

	void resolve()
	{
		current_total_cells_ = cell_vector_->occupied_count;
		add_food_to_grid();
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
		}
		thread_pool_.set_jobs(detection_jobs_);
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
		max_food_radius_ = 0.f;
		for (Food* food : *food_vector_)
		{
			Body* body = body_vector_->at(food->body_id_);
			const sf::Vector2f pos = body->get_pos();
			max_food_radius_ = std::max(max_food_radius_, body->get_radius());
			spatial_grid_.add_object(pos.x, pos.y, food->id_);
		}
		++food_grid_builds_;
		food_grid_full_buckets_ += spatial_grid_.full_buckets;
		food_grid_dropped_ids_ += spatial_grid_.dropped_objects;
		food_grid_overflow_ids_ += spatial_grid_.overflow_objects;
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
		const float search_radius = body->get_radius() + max_food_radius_ + 1.f;
		spatial_grid_.find_in_range(
			pos.x - search_radius, pos.y - search_radius,
			pos.x + search_radius, pos.y + search_radius,
			&tl_nearby_ids_);
		WorkerStats& worker_stats = worker_stats_[worker_index];
		const int grid_candidate_count = static_cast<int>(tl_nearby_ids_.size());
		worker_stats.grid_candidate_ids += static_cast<std::uint64_t>(grid_candidate_count);
		worker_stats.max_grid_candidates_per_cell = std::max(
			worker_stats.max_grid_candidates_per_cell, static_cast<std::uint64_t>(grid_candidate_count));

		resolve_bites_against_candidates(
			cell, body, tl_nearby_ids_, grid_candidate_count, cell_order, worker_index, resolution);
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