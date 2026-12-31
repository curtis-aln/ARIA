#include "../world.h"
#include <algorithm>
#include <cstdint>
#include <Utils/spatial_grid/simple_spatial_grid.h>

void World::update_statistics()
{
	WorldStatistics& stats = statistics_;

	// World statistics
	++stats.frames_since_last_gen_change;

	// Generation tracking - if the average generation has changed, we reset the frames_per_generation counter
	if (int(stats.tracked_generation_) != int(cell_manager_.get_statistics().average_generation))
	{
		stats.frames_per_generation = (stats.tracked_generation_ != 0.f)
			? (stats.iterations_ - stats.frames_since_last_gen_change) : stats.iterations_;
		stats.frames_since_last_gen_change = 0;
		stats.tracked_generation_ = cell_manager_.get_statistics().average_generation;
	}

	stats.iterations_per_second = iteration_clock_.get_average_frame_rate();
}


void World::copy_grid_data(const SimpleSpatialGrid& grid, SpatialGridData& data, bool draw)
{
	data.cells_x = grid.CellsX;
	data.cells_y = grid.CellsY;
	data.cell_max_capacity = grid.cell_max_capacity;
	data.world_width = grid.world_width;
	data.world_height = grid.world_height;
	data.cell_width = grid.cell_width;
	data.cell_height = grid.cell_height;
	data.total = data.max_in = data.full = data.empty = 0;
	data.inv = 0.f;

	// A slot is reused across frames. Keep its capacity, but only copy counts
	// for a visible overlay, including the padding of a rectangular Morton grid.
	if (draw)
		data.cell_capacities = grid.cell_capacities;
	else
		data.cell_capacities.clear();
}

void World::calculate_spatial_grid_statistics(SimpleSpatialGrid* grid, SpatialGridData& data)
{
	data.total = 0;
	data.max_in = 0;
	data.full = 0;
	data.empty = 0;
	for (size_t i = 0; i < grid->get_total_cells(); ++i)
	{
		const uint8_t cell_capacity = grid->cell_capacities[i];
		data.total += cell_capacity;
		data.max_in = std::max<int>(cell_capacity, data.max_in);
		if (cell_capacity == grid->cell_max_capacity)
			data.full++;
		if (cell_capacity == 0)
			data.empty++;
	}
	data.inv = data.total > 0 ? 1.f / static_cast<float>(data.total) : 0.f;
}

void World::push_history(const std::vector<float>& dist)
{
	const CellManagerStatistics& cm = cell_manager_.get_statistics();
	const FoodManagerStatistics& fm = food_manager_.get_statistics();
	m_history_.push(
		cell_manager_.get_cell_count(),      // live counts, not stats the snapshot patches later
		food_manager_.get_size(),
		dist,
		cm.average_mutation_strength,
		cm.average_offspring_count,
		cm.average_lifetime,
		cm.average_cells_per_protozoa,
		cm.average_tendon_count,
		cm.average_energy,
		cell_manager_.get_matter_count(),
		cell_manager_.get_all_tendons().size());
}

void World::update_wall_params()
{
	m_wall_params_.center = world_circular_bounds_.center_;
	m_wall_params_.world_radius = world_circular_bounds_.bounds_radius;
	m_wall_params_.repulsion_start = std::max(0.f, m_wall_params_.world_radius - kRepulsionZoneWidth);
	m_wall_params_.repulsion_start_sq = m_wall_params_.repulsion_start * m_wall_params_.repulsion_start;
	m_wall_params_.spring_k = kRepulsionCoeff / kRepulsionZoneWidth;
	m_wall_params_.gravity_k = world_toggles.central_gravity ? kCentralGravityCoeff : 0.f;
}