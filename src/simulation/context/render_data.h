#pragma once

#include <vector>
#include <SFML/Graphics/Color.hpp>
#include <SFML/Graphics/Texture.hpp>
#include <SFML/System/Vector2.hpp>
#include <Utils/o_vec/o_vec_snapshot.h>                    // OVecDebugImGuiSnapshot
#include <world/world_renderer/connection_renderer.h>      // Connection

// ─────────────────────────────────────────────────────────────────────────────
//  RenderData
//  Written by the update thread, read by the render thread.
//  Contains everything needed to draw the simulation without touching
//  live simulation objects.
// ─────────────────────────────────────────────────────────────────────────────
struct RenderData
{
	alignas(64) std::vector<sf::Vector2f> positions;
	alignas(64) std::vector<sf::Vector2f> velocities;
	alignas(64) std::vector<sf::Color>    outer_colors;
	alignas(64) std::vector<sf::Color>    inner_colors;
	alignas(64) std::vector<float>        radii;

	std::vector<Connection> tendon_connections;

	sf::Texture pheromone_texture;

	OVecDebugImGuiSnapshot cell_debug_snapshot;
	OVecDebugImGuiSnapshot food_debug_snapshot;
	OVecDebugImGuiSnapshot body_debug_snapshot;
	OVecDebugImGuiSnapshot tendon_debug_snapshot;

	void reserve(const int max_cells)
	{
		positions.resize(max_cells);
		velocities.resize(max_cells);
		outer_colors.resize(max_cells);
		inner_colors.resize(max_cells);
		radii.resize(max_cells);
		tendon_connections.resize(max_cells);
	}

	void clear_render_data()
	{
		positions.clear();
		velocities.clear();
		outer_colors.clear();
		inner_colors.clear();
		radii.clear();
	}
};