#include "../world.h"

void World::fill_snapshot(SimSnapshot& snapshot, const InputState& input)
{
	sf::FloatRect visible_bounds = input.visible_world;
	snapshot.render.clear_render_data();

	if (!cell_manager_.toggles_.show_only_newborns && world_toggles.render_food)
		food_manager_.update_position_data(snapshot.render, statistics_.iterations_);
	cell_manager_.update_position_container(snapshot.render, visible_bounds, cell_manager_.toggles_.show_only_newborns, world_toggles.render_cells, world_toggles.render_cells_matter);

	/* Data that goes to both the renderer and the ImGUI panels */
	snapshot.cell_manager_stats = cell_manager_.get_statistics();
	snapshot.world_stats = get_statistics(); // world statistics
	snapshot.food_manager_stats = food_manager_.get_statistics();

	snapshot.world_toggles = world_toggles;
	snapshot.food_toggles = food_manager_.toggles_;
	snapshot.cell_toggles = cell_manager_.toggles_;

	snapshot.env = env_;

	copy_render_data_to_snapshot(snapshot); // render data

	snapshot.world_stats.highlighted_food = food_manager_.selected_cells_indexes_.count;
	cell_manager_.fill_snapshot(snapshot, visible_bounds); // protozoa data

	copy_spatial_grids_to_snapshot(snapshot);

	// Pheromone grid data
	const PheromoneGrid* pheromone_grid = food_manager_.get_pheromone_grid();
	sf::Vector2f grid_size = pheromone_grid->get_grid_size();
	snapshot.food_manager_stats.pheromone_grid_cells_x = grid_size.x;
	snapshot.food_manager_stats.pheromone_grid_cells_y = grid_size.y;

	fill_selection_snapshot(snapshot);
}


void World::copy_render_data_to_snapshot(SimSnapshot& snapshot)
{
	RenderData& render_data = snapshot.render;

	snapshot.cell_manager_stats.cell_count = cell_manager_.get_cell_count();

	if (world_toggles.debug_mode)
	{
		render_data.body_debug_snapshot = FillSnapshot<Body>(dbg_bodies_, "Body", sf::Color::White);
		render_data.food_debug_snapshot = FillSnapshot<Food>(dbg_food_, "Food", sf::Color::White);
		render_data.tendon_debug_snapshot = FillSnapshot<Tendon>(dbg_tendons_, "Tendon", sf::Color::White);
		render_data.cell_debug_snapshot = FillSnapshot<Cell>(dbg_cells_, "Cell", sf::Color::White);
	}
}

void World::copy_spatial_grids_to_snapshot(SimSnapshot& snapshot)
{
	auto* cell_grid = get_spatial_grid();
	auto* food_grid = &food_eat_resolver_.get_spatial_grid();

	copy_grid_data(*food_grid, snapshot.food_grid, snapshot.world_toggles.draw_food_grid);
	copy_grid_data(*cell_grid, snapshot.cell_grid, snapshot.world_toggles.draw_collision_grid);
	copy_grid_data(*cell_manager_.get_new_born_cell_grid(), snapshot.newborn_grid, snapshot.cell_toggles.show_newborn_grid);

	if (world_toggles.track_spatial_grids)
	{
		calculate_spatial_grid_statistics(food_grid, snapshot.food_grid);
		calculate_spatial_grid_statistics(cell_grid, snapshot.cell_grid);
	}
}