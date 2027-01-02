/*
This class handles the resolution of cels trying to eat food. it is very optimized and this is the process it follows
Firstly All the food are appended to a spatial grid, to allow us to access nearby food from the cell positions.

Then we create one job per configured thread, each with its own BiteResolution object.

In the situation where a cell overlaps food, it will write the foods id to the bite resolution object and update its nutrients

After all worker jobs finish, we single-threadedly process their BiteResolutions and take the appropriate amount of nutrients from the food.

Foodmanager will handle if the food gets removed
*/

#pragma once

#include "../../Utils/thread_pool.h" // Multithreadding
#include <algorithm>
#include <cstdint>
#include <entities/body/body.h>
#include <entities/cell/cell.h>
#include <entities/cell/cell_settings.h>
#include <entities/food/food.h>
#include <functional>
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
	std::atomic<uint32_t> next_work_{ 0 };
	unsigned thread_count_ = 0;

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

	int  current_total_cells_ = 0;
	bool detection_jobs_built_ = false;

	bool quick_collision_jobs_built_ = false;

	// Shared by the threaded "fresh grid query" path and the single-threaded
// "cached candidates" path — the only place bite/collision logic lives.
	template <class FoodIdContainer>
	void resolve_bites_against_candidates(Cell* cell, Body* body, const FoodIdContainer& food_ids, int count, BiteResolution& resolution)
	{
		if (!cell->can_eat())
			return; // also skips all the distance math for digesting cells

		for (int i = 0; i < count; ++i)
		{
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

			resolution.add({ cell, static_cast<obj_idx>(food_id), f });
			return;
		}
	}

public:
	FoodEatResolver(
		o_vector<Food>* food_vector, o_vector<Body>* body_vector, o_vector<Cell>* cell_vector,
		unsigned thread_count, unsigned reserve_per_thread, sf::FloatRect world_bounds)
		: thread_count_(thread_count), food_vector_(food_vector), body_vector_(body_vector), cell_vector_(cell_vector),
		spatial_grid_(cells_x, cells_y, cell_max_capacity, world_bounds.size.x, world_bounds.size.y),
		world_bounds_(world_bounds), thread_pool_(thread_count), quick_collision_thread_pool_(thread_count)
	{
		if (thread_count_ == 0)
			throw std::invalid_argument("FoodEatResolver requires at least one thread");

		init_bite_resolutions(reserve_per_thread);
		init_jobs();
	}

	void ensure_detection_jobs_built()
	{
		if (detection_jobs_built_)
			return;

		detection_jobs_.clear();
		detection_jobs_.reserve(thread_count_);

		// For each of the threads
		for (int t = 0; t < (int)thread_count_; ++t)
		{
			detection_jobs_.emplace_back([this, t] {
				const int total_cells = current_total_cells_;
				if (total_cells == 0)
					return;

				const int chunk = std::max(1, (total_cells + (int)thread_count_ - 1) / (int)thread_count_);
				const int begin = t * chunk;
				if (begin >= total_cells)
					return;
				const int end = std::min(begin + chunk, total_cells);

				for (int k = begin; k < end; ++k)
				{
					const int cell_id = cell_vector_->occupied_list[k];
					Cell* cell = cell_vector_->at(cell_id);
					Body* body = body_vector_->at(cell->body_id_);
					detect_bite_for_cell(cell, body, bite_resolutions_[t]);
				}
				});
		}

		thread_pool_.set_jobs(detection_jobs_);   // only ever called this once
		detection_jobs_built_ = true;
	}

	void ensure_quick_collision_jobs_built()
	{
		if (quick_collision_jobs_built_)
			return;

		quick_collision_jobs_.clear();
		quick_collision_jobs_.reserve(thread_count_);

		for (int t = 0; t < (int)thread_count_; ++t)
		{
			quick_collision_jobs_.emplace_back([this, t] {
				const int total_cells = current_total_cells_;
				if (total_cells == 0)
					return;

				const int chunk = std::max(1, (total_cells + (int)thread_count_ - 1) / (int)thread_count_);
				const int begin = t * chunk;
				if (begin >= total_cells)
					return;
				const int end = std::min(begin + chunk, total_cells);

				for (int k = begin; k < end; ++k)
				{
					const int cell_id = cell_vector_->occupied_list[k];
					Cell* cell = cell_vector_->at(cell_id);

					if (cell->nearby_food_ids_size_ == 0)
						continue;

					Body* body = body_vector_->at(cell->body_id_);
					resolve_bites_against_candidates(cell, body, cell->nearby_food_ids_, cell->nearby_food_ids_size_, bite_resolutions_[t]);
				}
				});
		}

		quick_collision_thread_pool_.set_jobs(quick_collision_jobs_);
		quick_collision_jobs_built_ = true;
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

		ensure_detection_jobs_built();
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
					detect_bite_for_cell(cell, body_vector_->at(cell->body_id_), bite_resolutions_[t]);
					});
				});

			quick_collision_jobs_.emplace_back([this, t] {
				drain(next_work_, (uint32_t)current_total_cells_, 128, [&](uint32_t k) {
					Cell* cell = cell_vector_->at(cell_vector_->occupied_list[k]);
					if (cell->nearby_food_ids_size_ == 0) return;
					resolve_bites_against_candidates(cell, body_vector_->at(cell->body_id_),
						cell->nearby_food_ids_, cell->nearby_food_ids_size_, bite_resolutions_[t]);
					});
				});
		}
		thread_pool_.set_jobs(detection_jobs_);
		quick_collision_thread_pool_.set_jobs(quick_collision_jobs_);
	}

	void init_bite_resolutions(int reserve_per_thread)
	{
		bite_resolutions_.resize(thread_count_, BiteResolution(reserve_per_thread));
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
	

	void detect_bite_for_cell(Cell* cell, Body* body, BiteResolution& resolution)
	{
		const sf::Vector2f pos = body->get_pos();
		cell->nearby_food_ids_size_ = 0;

		tl_nearby_ids_.count = 0;
		spatial_grid_.find(pos.x, pos.y, &tl_nearby_ids_);

		const int cache_capacity = (int)cell->nearby_food_ids_.size();
		for (int i = 0; i < tl_nearby_ids_.count && i < cache_capacity; ++i)
		{

			cell->nearby_food_ids_[cell->nearby_food_ids_size_++] = tl_nearby_ids_[i];
		}

		resolve_bites_against_candidates(cell, body, tl_nearby_ids_, tl_nearby_ids_.count, resolution);
	}

	void resolve_existing_detections()
	{
		clear_bite_resolutions();

		current_total_cells_ = cell_vector_->occupied_count;
		if (current_total_cells_ == 0)
			return;

		ensure_quick_collision_jobs_built();
		next_work_.store(0, std::memory_order_relaxed);
		quick_collision_thread_pool_.run_and_wait();

		food_bite_resolution();
	}

	// This function will resolve the bites, by taking the appropriate amount of nutrients from the food and adding it to the cell
	void food_bite_resolution()
	{
		for (BiteResolution& br : bite_resolutions_)
		{
			for (const Bite& b : br)
			{
				Food* food = food_vector_->at(b.food_id);
				const float take = std::min({ CellSettings::bite_amount * b.force,
							  food->nutrients,
							  b.cell->max_nutrients - b.cell->nutrients_ });
				if (take <= 0.f)
					continue;

				if (b.cell->eat(take))      // re-checks digestion; first claimant wins
					food->nutrients -= take;
			}
		}
	}
};