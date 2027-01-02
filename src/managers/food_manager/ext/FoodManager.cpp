#include "../food_manager.h"
#include <cstdint>
#include <entities/body/body.h>
#include <entities/food/food.h>
#include <entities/food/food_settings.h>
#include <managers/food_manager/food_manager_settings.h>
#include <SFML/Graphics/Color.hpp>
#include <SFML/Graphics/RenderWindow.hpp>
#include <SFML/System/Vector2.hpp>
#include <simulation/context/sim_command.h>
#include <Utils/pheromones/pheromone_grid.h>
#include <Utils/o_vec/o_vector.hpp>
#include <world/world_border.h>
#include <world/world_settings.h>


FoodManager::FoodManager(sf::RenderWindow* window, WorldBorder* world_bounds, o_vector<Body>* bodies)
	: world_bounds_(world_bounds), bodies_(bodies),
	pheromone_grid(1u << pheromone_grid_power, 1u << pheromone_grid_power,
		WorldSettings::bounds_radius * 2.f, WorldSettings::bounds_radius * 2.f,
		WorldSettings::updating_threads)
{
	std::cout << "[startup] FoodManager ready (initial/max food: " << FoodManagerSettings::initial_food
		<< '/' << FoodManagerSettings::max_food << ").\n";
}

void FoodManager::initial_iterations()
{
	constexpr int initial_iterations = 2000;
	std::cout << "[startup] Preparing food system (" << initial_iterations << " startup updates)...\n";
	for (int i = 0; i < initial_iterations; ++i)
	{
		update(i);
	}
	std::cout << "[startup] Food system ready.\n";
}


void FoodManager::update(int iterations)
{
	if (!food_container_full())
	{
		spawn_random_food();
		spawn_food_mitosis();
	}

	update_food();

	update_statistics();
	handle_food_death();
	fill_pheromone_grid(iterations);
}

// handle_food_death: staggered deposits, deferred removal, step on phase 0
void FoodManager::handle_food_death()
{
	dead_ids_.clear();
	for (Food* food : food_vector)
		if (food->is_food_dead()) { dead_ids_.push_back(food->id_); continue; }
	
	for (int id : dead_ids_) 
		remove_food(id);

}

void FoodManager::fill_pheromone_grid(int iterations)
{
	/* Each food deposits once per `freq` ticks, staggered by id. */
	if (!toggles_.update_pheromone_grid)
		return;                                   // old version still looped over every food when this was off

	const int freq = std::max(1, pheromone_update_freq);
	const int phase = iterations % freq;

	const size_t slots = food_vector.raw_object_store_.size();
	for (size_t id = phase; id < slots; id += freq)
	{
		if (!food_vector.active_[id])             // slot is in the free list
			continue;

		const Food* food = food_vector.at(static_cast<unsigned>(id));
		const sf::Vector2f p = bodies_->at(food->body_id_)->get_pos();
		pheromone_grid.add_pheromone(p.x, p.y);   // uses deposit_amount
	}

	if (phase == 0)
		pheromone_grid.step();
}



void FoodManager::update_position_data(RenderData& food_data, int iterations)
{
	size_t current_vector_size = food_data.positions.size();
	size_t food_count = food_vector.size();
	size_t reserve_to = current_vector_size + food_count;

	food_data.positions.reserve(reserve_to);
	food_data.radii.reserve(reserve_to);
	food_data.inner_colors.reserve(reserve_to);
	food_data.outer_colors.reserve(reserve_to);
	food_data.velocities.reserve(reserve_to);
	food_data.ages.reserve(reserve_to);
	food_data.ids.reserve(reserve_to);


	// update_position_data: no modulo, no texture copy
	if (toggles_.render_pheromone_grid
		&& iterations % std::max(1, pheromone_render_freq) == 0)
	{
		if (pheromone_grid.needs_render())
			pheromone_grid.bake_pixels();

		PheromoneImage& img = food_data.pheromone;
		if (img.version != pheromone_grid.baked_version())
		{
			img.pixels = pheromone_grid.pixels();
			const sf::Vector2i d = pheromone_grid.get_cell_dimensions();
			img.size = { static_cast<unsigned>(d.x), static_cast<unsigned>(d.y) };
			img.cell_size = pheromone_grid.get_grid_size();
			img.version = pheromone_grid.baked_version();
		}
	}

	for (Food* food : food_vector)
	{
		Body* body = bodies_->at(food->body_id_);

		food_data.positions.push_back(body->get_pos());
		food_data.radii.push_back(body->get_radius());
		food_data.velocities.push_back(body->get_vel());
		food_data.ages.push_back(food->age);
		food_data.ids.push_back(food->id_);

		// handling color
		sf::Color inner_col_copy = food->color_inner;
		sf::Color outer_col_copy = food->color_outer;
		Food::set_foods_color_transparency(inner_col_copy, food->inner_transparency, food->nutrients, food->age);
		Food::set_foods_color_transparency(outer_col_copy, food->outer_transparency, food->nutrients, food->age);
		food_data.inner_colors.push_back(inner_col_copy);
		food_data.outer_colors.push_back(outer_col_copy);

	}

	food_data.food_range = food_data.range_since(current_vector_size);
}


// world interacting with the food
void FoodManager::remove_food(const int food_id)
{
	// Fetching the food that we want to remove and using its body_id to find the body we want to remove
	Food* food = food_vector.at(food_id);
	Body* body = bodies_->at(food->body_id_);

	// we now reset the body and the food
	body->reset();
	food->reset();

	// and remove them from their respective vectors
	food_vector.remove(food_id);
	bodies_->remove(body->id_);
}

bool FoodManager::has_food_with_body_id(int body_id) const
{
	for (Food* food : food_vector)
	{
		if (food->body_id_ == body_id)
			return true;
	}
	return false;
}

void FoodManager::handle_food_manager_event(SimCommand& cmd)
{
	switch (cmd.type)
	{
	case CommandType::SetFoodToggle:
		set_toggle_byte(toggles_, cmd.int_val, cmd.bool_val);
		break;

	case CommandType::SetRandomSpawnsPerFrame:
		FoodManagerSettings::food_random_spawn_per_frame = cmd.int_val;
		break;

	case CommandType::SetRandomSpawnChance:
		FoodManagerSettings::food_random_spawn_chance = cmd.float_val;
		break;

	case CommandType::SetMitosisConstant:
		FoodManagerSettings::spawn_proportionality_constant = cmd.float_val;
		break;

	case CommandType::SetPheromoneUpdatingSteps:
		PheromoneGridSettings::substeps = cmd.int_val;
		break;

	case CommandType::SetPheromoneDecayRate:
		PheromoneGridSettings::decay_rate = cmd.float_val;
		break;

	case CommandType::SetPheromoneDiffusionRate:
		PheromoneGridSettings::diffuse_rate = cmd.float_val;
		break;

	case CommandType::SetPheromoneDepositAmount:
		PheromoneGridSettings::deposit_amount = cmd.float_val;
		break;

	case CommandType::SetPheromoneMaxPheromone:
		PheromoneGridSettings::max_pheromone = cmd.float_val;
		break;

	case CommandType::SetMaxNutrients:
		FoodSettings::final_nutrients = cmd.float_val;
		break;

	case  CommandType::SetFoodNutrientsDevelopmentTime:
		FoodSettings::nutrient_development_time = static_cast<uint16_t>(cmd.int_val);
		break;

	case  CommandType::SetFoodFriction:
		FoodManagerSettings::friction = cmd.float_val;
		break;

	case CommandType::SetFoodReproductiveCooldown:
		FoodSettings::repro_cooldown = static_cast<size_t>(cmd.float_val);
		break;

	case  CommandType::SetFoodDeathAge:
		FoodSettings::death_age = cmd.int_val;
		break;

	case  CommandType::SetFoodDeathChance:
		FoodManagerSettings::death_age_chance = cmd.float_val;
		break;

	case  CommandType::SetFoodReproductiveThreshold:
		FoodSettings::nutrient_reproductive_threshold = cmd.float_val;
		break;

	case CommandType::SetPheromoneUpdateFrequency:
		FoodManagerSettings::pheromone_update_freq = cmd.int_val;
		break;

	case  CommandType::SetPheromoneRenderFrequency:
		FoodManagerSettings::pheromone_render_freq = cmd.int_val;
		break;

	case CommandType::SetVibrationStrength:
		FoodManagerSettings::vibration_strength = cmd.float_val;
		break;

	case CommandType::SetVibrationFrequency:
		FoodManagerSettings::vibration_frequency = cmd.int_val;
		break;

	case CommandType::SetLaunchStrength:
		FoodManagerSettings::food_launch_strength = cmd.float_val;
		break;

	case CommandType::SetLaunchChance:
		FoodManagerSettings::food_launch_chance = cmd.float_val;
		break;

	case CommandType::SetMaxFoodCount:
		FoodManagerSettings::max_food = cmd.int_val;
		break;

	case CommandType::SetNutrientReproThresh:
		FoodSettings::nutrient_reproductive_threshold = cmd.float_val;
		break;

	case CommandType::SetDevelopmentTime:
		FoodSettings::nutrient_development_time = cmd.int_val;
		break;

	case CommandType::SetReproCooldown:
		FoodSettings::repro_cooldown = cmd.int_val;
		break;

	case CommandType::SetFoodSpawnDist:
		FoodSettings::food_offspring_spawn_distance = cmd.float_val;
		break;

	case CommandType::SetNutrientToRadius:
		FoodSettings::nutrients_to_mass_scale = cmd.float_val;
		break;

	case CommandType::SetDragCoefficient:
		FoodManagerSettings::kDragLinearCoeff = cmd.float_val;
		break;

	case CommandType::SetInitialNutrients:
		FoodSettings::initial_nutrients = cmd.float_val;
		break;
	}
}