#pragma once

struct FoodManagerStatistics
{
	int   food_count = 0;

	float pheromone_grid_cells_x = 0;
	float pheromone_grid_cells_y = 0;

	float pheromone_cell_width = 0;
	float pheromone_cell_height = 0;

	float pheromone_total = 0.f;
	float pheromone_max = 0.f;
	int   pheromone_active = 0;
	int   pheromone_cells = 0;
};