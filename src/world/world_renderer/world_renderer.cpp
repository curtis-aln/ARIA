#include "world_renderer.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <iostream>

#include <managers/cell_manager/cell_manager_settings.h>
#include <managers/food_manager/food_manager_settings.h>

namespace
{
	constexpr float world_border_thickness = 68.f;       // thickness of the circular world border
	constexpr int   border_point_count = 256;
	constexpr float spatial_grid_query_radius = 500.f;
	constexpr int   influence_point_count = 90;

	const sf::Color border_color = { 170, 200, 255, 100 };    // color of the circular world border
	const sf::Color influence_color = { 200, 215, 255, 100 }; // color of the mouse influence ring
}


uint32_t compute_grid_cell_count(float world_size, float target_cell_size)
{
	target_cell_size = std::max(target_cell_size, 1.f); // guard div-by-zero / negative sizes

	const float cells = std::ceil(std::max(world_size, 0.f) / target_cell_size);
	const uint32_t raw_cells = static_cast<uint32_t>(std::min(cells, 1073741824.f));
	return std::bit_ceil(std::max(raw_cells, 1u)); // next power of 2, min 1
}


// ─────────────────────────────────────────────────────────────────────────────
//  Construction
// ─────────────────────────────────────────────────────────────────────────────
WorldRenderer::WorldRenderer(
	sf::RenderWindow* window,
	SimpleSpatialGrid* collision_grid,
	SimpleSpatialGrid* food_grid,
	SimpleSpatialGrid* newborn_grid,
	sf::FloatRect& bounds_rect,
	WorldBorder& circular_bounds)
	:
	m_target_(window),
	collision_grid_renderer_(collision_grid),
	food_grid_renderer_(food_grid),
	newborn_grid_renderer_(newborn_grid)
{
	InfiniteGridSettings::color = grid_color;

	init_circle_renderers();
	init_world_border_renderer(circular_bounds);
	init_influence_renderer();
}

void WorldRenderer::init_circle_renderers()
{
	/* One batch per optical pass and entity kind. Per frame they are submitted as absorb, body, rim. */
	using S = CellSpecies;
	const size_t max_cells = CellManagerSettings::max_cells;
	const size_t max_food = static_cast<size_t>(FoodManagerSettings::max_food);

	bool ok = true;
	const auto init_species = [&](SpeciesBatches& b, const S species, const size_t capacity, const bool has_absorb)
		{
			if (has_absorb)
				ok = b.absorb.init_profile(species, CellProfile::Absorb, capacity) && ok;
			ok = b.body.init_profile(species, CellProfile::Body, capacity) && ok;
			ok = b.rim.init_profile(species, CellProfile::Rim, capacity) && ok;
		};

	init_species(cell_batches_, S::Cell, max_cells, true);
	init_species(matter_batches_, S::Matter, max_cells, true);   // assumption: replace with the matter container's capacity if it differs
	init_species(food_batches_, S::Food, max_food, false);

	ok = connection_renderer_.init() && ok;

	if (!ok)
		std::cout << "[Warning]: Failed to build the cell sprite textures." << std::endl;
}

void WorldRenderer::init_world_border_renderer(const WorldBorder& circular_bounds)
{
	world_border_renderer_.setRadius(circular_bounds.bounds_radius);
	world_border_renderer_.setFillColor(sf::Color(0, 0, 0, 0));
	world_border_renderer_.setPointCount(border_point_count);
	world_border_renderer_.setOutlineColor(border_color);
	world_border_renderer_.setOutlineThickness(world_border_thickness);
}

void WorldRenderer::init_influence_renderer()
{
	influence_circle_.setPointCount(influence_point_count);
	influence_circle_.setFillColor(sf::Color(0, 0, 0, 0));
	influence_circle_.setOutlineColor(influence_color);
}


// ─────────────────────────────────────────────────────────────────────────────
//  Per-frame entry point
// ─────────────────────────────────────────────────────────────────────────────
void WorldRenderer::render(sf::RenderTarget& target, const SimSnapshot& snapshot, const sf::Vector2f mouse_pos)
{
	m_target_ = &target;

	render_pheromone_grid(snapshot);           // renders the pheromones that are left behind by the cells

	render_visual_grid(snapshot);              // renders the faint grid in the background of the simulation
	render_spatial_grids(snapshot, mouse_pos); // renders the spatial grids for food, collision, and newborn cells if enabled
	render_tendons(snapshot);                  // renders the springs that connect the cells together
	render_protozoa(snapshot);                 // renders the protozoa (cells) and their debug overlays
	draw_protozoa_debug(snapshot);             // If a protozoa is selected and debug mode is enabled, draw additional debug information for it.

	render_influence_radii(snapshot);          // renders a circle around the mouse to show its influence radius when adding or removing entities

	render_world_border(snapshot);             // renders the circular world border
}


// ─────────────────────────────────────────────────────────────────────────────
//  World, grids, pheromones, mouse
// ─────────────────────────────────────────────────────────────────────────────
void WorldRenderer::render_world_border(const SimSnapshot& snapshot)
{
	if (!snapshot.world_toggles.draw_world_border || border_alpha_ <= 0.f)
		return;

	sf::Color color = border_color;
	color.a = static_cast<std::uint8_t>(color.a * std::min(border_alpha_, 1.f));
	if (world_border_renderer_.getOutlineColor() != color)
		world_border_renderer_.setOutlineColor(color);
	m_target_->draw(world_border_renderer_);
}

void WorldRenderer::render_pheromone_grid(const SimSnapshot& snapshot)
{
	if (!snapshot.food_toggles.render_pheromone_grid)
		return;

	heatmap_.update(snapshot.render.pheromone);
	if (heatmap_.has_image())
		m_target_->draw(heatmap_.sprite());
}

void WorldRenderer::render_visual_grid(const SimSnapshot& snapshot)
{
	if (!snapshot.world_toggles.draw_background_grid)
		return;

	visual_grid_.update(*m_target_);   // reads the camera from the window's current view
	visual_grid_.draw(*m_target_);
}

void WorldRenderer::render_spatial_grids(const SimSnapshot& snapshot, const sf::Vector2f mouse_pos)
{
	if (snapshot.world_toggles.draw_food_grid) // renders the food grid if the toggle is enabled
		food_grid_renderer_.render(*m_target_, mouse_pos, spatial_grid_query_radius);

	if (snapshot.world_toggles.draw_collision_grid) // renders the collision grid if the toggle is enabled
		collision_grid_renderer_.render(*m_target_, mouse_pos, spatial_grid_query_radius);

	if (snapshot.cell_toggles.show_newborn_grid) // renders the newborn grid if the toggle is enabled
		newborn_grid_renderer_.render(*m_target_, mouse_pos, spatial_grid_query_radius);
}

void WorldRenderer::render_influence_radii(const SimSnapshot& snapshot)
{
	// renders a circle around the mouse to show its influence radius when adding or removing entities
	if (!snapshot.world_toggles.show_influence_radius)
		return;

	const float radius = snapshot.world_stats.mouse_radius;

	// Only rebuild the 90-point vertex array when the radius actually changes.
	if (radius != influence_radius_)
	{
		influence_radius_ = radius;
		influence_circle_.setRadius(radius);
		influence_circle_.setOutlineThickness(2.f + radius / 150.f);
	}

	const sf::Vector2f mouse_pos = { snapshot.sim_stats.mouse_pos_x, snapshot.sim_stats.mouse_pos_y };
	influence_circle_.setPosition(mouse_pos - sf::Vector2f(radius, radius));

	m_target_->draw(influence_circle_);
}