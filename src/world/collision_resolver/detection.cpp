#include "collision_resolver.h"

// This function runs the collision detection for all grid cells in parallel using the thread pool
void CollisionResolver::run_collision_detection()
{
	// clearing collision vectors for each thread
	for (auto& collision_vector : collision_indexes_)
		collision_vector.clear();

	const auto prepare_start = std::chrono::steady_clock::now();
	prepare_collision_detection();
	prepare_ns_ += static_cast<std::uint64_t>(
		std::chrono::duration_cast<std::chrono::nanoseconds>(
			std::chrono::steady_clock::now() - prepare_start).count());
	++prepare_calls_;
	if (active_cells_.empty())
		return;

	const auto dispatch_start = std::chrono::steady_clock::now();
	collision_thread_pool_.run_and_wait();
	full_dispatch_ns_ += static_cast<std::uint64_t>(
		std::chrono::duration_cast<std::chrono::nanoseconds>(
			std::chrono::steady_clock::now() - dispatch_start).count());
	++full_dispatches_;
	for (const CollisionVector& collisions : collision_indexes_)
		full_collision_pairs_ += static_cast<std::uint64_t>(collisions.size());
}

// This function runs the collision detection for a single grid cell, and adds any detected collisions to the provided collision_vector
void CollisionResolver::primitive_detect_collisions_for_grid_cell(
	const int grid_cell_id, CollisionVector& collision_vector, const unsigned worker_index)
{
	if (spatial_grid_.cell_capacities[grid_cell_id] == 0)
		return;

	// Filling the nearby_ids with all the particles in this cell and the neighbouring cells
	spatial_grid_.find_from_index(grid_cell_id, &tl_nearby_ids_);
	WorkerTiming& timing = worker_timings_[worker_index];
	timing.full_query_candidates += tl_nearby_ids_.count;
	timing.full_query_drops += tl_nearby_ids_.dropped_count;

	const uint8_t self_size = spatial_grid_.cell_capacities[grid_cell_id];
	const auto* self_contents = &spatial_grid_.grid[grid_cell_id * spatial_grid_.cell_max_capacity];

	// For each particle in this cell, check for collisions with all nearby particles
	for (uint8_t idx = 0; idx < self_size; ++idx)
		check_collisions_for_body(self_contents[idx], tl_nearby_ids_, collision_vector, worker_index, -1);
}

void CollisionResolver::detect_collisions_for_grid_cell(
	const int grid_cell_id, FixedSpan<uint32_t>& nearby_ids, CollisionVector& collision_vector, const unsigned worker_index)
{
	// This function handles all the collision detection for a grid cell, it is far more computationally efficient
	// to collect all the particles around and in this cell into nearby_id's and then for each particle in this cell, check for collisions
	// than it is to go over each particle and re-calculate its nearby neighbours

		if (spatial_grid_.cell_capacities[grid_cell_id] == 0)
			return;

		nearby_ids.clear();

		const int cell_index_x = grid_cell_id % spatial_grid_.CellsX;
		const int cell_index_y = grid_cell_id / spatial_grid_.CellsX;

		const uint8_t self_size = spatial_grid_.cell_capacities[grid_cell_id];
		const auto* self_contents = &spatial_grid_.grid[grid_cell_id * spatial_grid_.cell_max_capacity];

		const float cell_w = spatial_grid_.cell_width;
		const float cell_h = spatial_grid_.cell_height;
		const float cell_min_x = cell_index_x * cell_w;
		const float cell_min_y = cell_index_y * cell_h;
		const float cell_max_x = cell_min_x + cell_w;
		const float cell_max_y = cell_min_y + cell_h;

		for (uint8_t idx = 0; idx < self_size; ++idx)
			nearby_ids.add(self_contents[idx]);

		const int self_only_count = nearby_ids.count;

		bool border_flags[cell_max_capacity] = {};
		uint8_t border_count = 0;

		for (uint8_t idx = 0; idx < self_size; ++idx)
		{
			const int pid = self_contents[idx];
			Body* particle = collision_bodies_->at(pid);

			const sf::Vector2f pos = particle->get_pos();
			const float ax = pos.x;
			const float ay = pos.y;
			const float r = particle->get_radius();

			if (!(ax - r >= cell_min_x && ax + r <= cell_max_x &&
				ay - r >= cell_min_y && ay + r <= cell_max_y))
			{
				border_flags[idx] = true;
				++border_count;
			}
		}

		if (border_count > 0)
		{
			update_nearby_container(cell_index_x + 1, cell_index_y, nearby_ids);
			update_nearby_container(cell_index_x - 1, cell_index_y + 1, nearby_ids);
			update_nearby_container(cell_index_x, cell_index_y + 1, nearby_ids);
			update_nearby_container(cell_index_x + 1, cell_index_y + 1, nearby_ids);
		}

		worker_timings_[worker_index].full_query_candidates += nearby_ids.count;
		worker_timings_[worker_index].full_query_drops += nearby_ids.dropped_count;

		for (uint8_t idx = 0; idx < self_size; ++idx)
		{
			const int pid = self_contents[idx];
			if (border_flags[idx])
				check_collisions_for_body(pid, nearby_ids, collision_vector, worker_index, -1);
			else
				check_collisions_for_body(pid, nearby_ids, collision_vector, worker_index, self_only_count);
		}
	}


void CollisionResolver::update_nearby_container(const int32_t neighbour_index_x, const int32_t neighbour_index_y, FixedSpan<uint32_t>& nearby_ids)
{
	// Out of bounds check
	if (neighbour_index_x < 0 || neighbour_index_x >= static_cast<int>(spatial_grid_.CellsX) ||
		neighbour_index_y < 0 || neighbour_index_y >= static_cast<int>(spatial_grid_.CellsY))
		return;

	const uint32_t neighbour_index = neighbour_index_y * spatial_grid_.CellsX + neighbour_index_x;
	const uint8_t size = spatial_grid_.cell_capacities[neighbour_index];

	// we multiply by grid.cell_max_capacity because the grid is a flat 1D array, and each cell has a fixed capacity
	const auto* contents = &spatial_grid_.grid[neighbour_index * spatial_grid_.cell_max_capacity];
	for (uint8_t idx = 0; idx < size; ++idx)
		nearby_ids.add(contents[idx]);
}

void CollisionResolver::check_collisions_for_body(
	const BodyId collision_body_id,
	const FixedSpan<obj_idx>& nearby_ids,
	CollisionVector& collision_vector,
	const unsigned worker_index,
	int check_count)
{
	const int limit = (check_count < 0) ? nearby_ids.count : check_count;
	WorkerTiming& timing = worker_timings_[worker_index];
	Body* body = collision_bodies_->at(collision_body_id);
	body->nearby_ids_size_ = 0;                       // rebuild the cache each detection pass
	bool cache_truncated = false;

	const sf::Vector2f pa = body->get_pos();
	const float ra = body->get_radius();
	std::uint64_t nearby_candidate_count = 0;

	for (int idx = 0; idx < limit; ++idx)
	{
		const BodyId id = nearby_ids.buffer[idx];
		if (id <= collision_body_id) continue;

		const Body* other = collision_bodies_->at(id);
		++timing.full_pair_checks;
		body2bodycollisiondetection(body, other, collision_vector);


		
		const float skin = 0.5f * ra;
		const float reach = ra + other->get_radius() + skin;
		if ((pa - other->get_pos()).lengthSquared() < reach * reach)
		{
			++nearby_candidate_count;
			if (body->nearby_ids_size_ < body->nearby_ids_.size())
				body->nearby_ids_[body->nearby_ids_size_++] = id;
			else
			{
				cache_truncated = true;
				++timing.full_cache_omitted;
			}
		}
	}
	if (cache_truncated)
		++timing.full_cache_truncations;
	timing.full_cache_ids += body->nearby_ids_size_;
	timing.max_full_cache_ids = std::max(timing.max_full_cache_ids, nearby_candidate_count);
}

bool CollisionResolver::body2bodycollisiondetection(
	const Body* protozoa_cell, const Body* other_cell, CollisionVector& collision_vector)
{
	const sf::Vector2f pos = protozoa_cell->get_pos();
	const float ax = pos.x;
	const float ay = pos.y;
	const float rad_a = protozoa_cell->get_radius();

	const sf::Vector2f other_pos = other_cell->get_pos();

	const float rad_b = other_cell->get_radius(); // Todo - dynamic radii
	const float rad_sq = (rad_a + rad_b) * (rad_a + rad_b);
	const float dx = ax - other_pos.x;
	const float dy = ay - other_pos.y;
	const float length_sq = dx * dx + dy * dy;

	const bool colliding = (length_sq < rad_sq && length_sq >= 0.01f);
	if (colliding)
		collision_vector.add(protozoa_cell->id_, other_cell->id_);
	return colliding;
}