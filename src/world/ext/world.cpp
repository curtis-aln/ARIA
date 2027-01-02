#include "../world.h"

#include "../../entities/genome/cell_genome.h"
#include <entities/body/body.h>
#include <entities/cell/cell.h>
#include <entities/food/food.h>
#include <entities/spring/spring.h>
#include <managers/cell_manager/organism_tracker/organism_tracker.h>
#include <SFML/Graphics/Color.hpp>
#include <SFML/Graphics/Rect.hpp>
#include <SFML/Graphics/RenderWindow.hpp>
#include <SFML/System/Vector2.hpp>
#include <SFML/Window/Keyboard.hpp>
#include <simulation/context/sim_command.h>
#include <simulation/context/sim_snapshot.h>
#include <Utils/pheromones/pheromone_grid.h>
#include <Utils/o_vec/o_vec_snapshot.h>
#include <world/world_border.h>
#include <world/world_settings.h>

World::World(sf::RenderWindow* window) : m_window_(window)
{
	std::cout << "[startup] Initializing world state (radius: " << WorldSettings::bounds_radius
		<< ", update threads: " << WorldSettings::updating_threads << ")...\n";

	update_wall_params();
	food_manager_.create_food_pool(food_manager_.initial_food);
	bound_bodies();

	max_bounds_radius = bounds_radius;
	std::cout << "[startup] World state ready.\n";
}



void World::render(sf::RenderTarget& target, const SimSnapshot& snapshot, const sf::Vector2f mouse_pos)
{
	world_renderer_.render(target, snapshot, mouse_pos);
	//cell_manager_.new_born_cell_grid_renderer_.render(*m_window_, mouse_pos, 800.f);
}

void World::reset_world()
{
	// Resetting the food manager
	food_manager_.reset_food_manager();
	// Resetting the cell manager
	cell_manager_.reset_cell_manager();

	// Resetting the world information and Statistics
	statistics_.reset();
	world_toggles = WorldToggles{};

	m_history_.reset();

	tick_count_ = 0;

	selection_ = {};
}


