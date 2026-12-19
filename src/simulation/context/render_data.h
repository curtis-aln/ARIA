#pragma once
#include <vector>
#include <cstdint>

#include <SFML/Graphics/Color.hpp>
#include <SFML/System/Vector2.hpp>
#include <Utils/o_vec/o_vec_snapshot.h>
#include <Utils/pheromones/pheromone_image.h>
#include <world/world_renderer/connection.h>

// A slice of the RenderData arrays holding one kind of entity, recorded by whoever appends them
struct RenderRange
{
	uint32_t first = 0;
	uint32_t count = 0;
};

// ─────────────────────────────────────────────────────────────────────────────
//  RenderData
//  Written by the update thread, read by the render thread.
//  Contains everything needed to draw the simulation without touching
//  live simulation objects.
// ─────────────────────────────────────────────────────────────────────────────
struct RenderData
{
	RenderRange cell_range, matter_range, food_range;

	[[nodiscard]] RenderRange range_since(const size_t first) const
	{
		return { static_cast<uint32_t>(first), static_cast<uint32_t>(positions.size() - first) };
	}

	alignas(64) std::vector<sf::Vector2f> positions;
	alignas(64) std::vector<sf::Vector2f> velocities;
	alignas(64) std::vector<sf::Color>    outer_colors;
	alignas(64) std::vector<sf::Color>    inner_colors;
	alignas(64) std::vector<float>        radii;

	std::vector<Connection> tendon_connections;

	PheromoneImage pheromone;

	OVecDebugImGuiSnapshot cell_debug_snapshot;
	OVecDebugImGuiSnapshot food_debug_snapshot;
	OVecDebugImGuiSnapshot body_debug_snapshot;
	OVecDebugImGuiSnapshot tendon_debug_snapshot;

	std::vector<uint32_t> ids{}, ages{};

	void reserve(const int max_cells)
	{
		positions.reserve(max_cells);
		velocities.reserve(max_cells);
		outer_colors.reserve(max_cells);
		inner_colors.reserve(max_cells);
		radii.reserve(max_cells);
		tendon_connections.reserve(max_cells);
	}

	void clear_render_data()
	{
		positions.clear();
		velocities.clear();
		outer_colors.clear();
		inner_colors.clear();
		radii.clear();

		ids.clear();
		ages.clear();

		cell_range = matter_range = food_range = {};
	}
};