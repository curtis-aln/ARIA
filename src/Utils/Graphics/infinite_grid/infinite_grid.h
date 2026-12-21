#pragma once

#include <SFML/Graphics/Color.hpp>
#include <SFML/Graphics/RenderTarget.hpp>
#include <SFML/Graphics/Vertex.hpp>
#include <SFML/Graphics/View.hpp>
#include <SFML/System/Vector2.hpp>
#include <vector>

#include "grid_levels.h"

// User-facing knobs. Render thread only (written by the UI, read by InfiniteGrid), like BackdropSettings.
struct InfiniteGridSettings
{
	inline static bool      enabled = true;
	inline static int       levels = 1;             // levels visible at once
	inline static int       subdivision = 4;        // cells per axis each level splits into
	inline static float     base_spacing = 80.f;    // world units between level-0 lines; match a world cell size to align with it
	inline static float     fine_px = 160.f;        // on-screen spacing at which the finest level is fully visible
	inline static float     minor_alpha = 0.25f;    // opacity of the finest level
	inline static float     major_alpha = 0.60f;    // opacity of the coarsest level
	inline static int       line_px = 2;            // line thickness in screen pixels

	inline static int       max_depth = 4;          // subdivisions allowed below level 0 (0 = never finer than base_spacing); -1 = unlimited
	inline static float     fade_start_zoom = 0.25f; // zooming out, the grid starts to fade at this zoom (pixels per world unit)
	inline static float     fade_end_zoom = 0.05f;   // ...and is completely gone at this zoom; <= 0 disables the far fade

	inline static sf::Color color{ 75, 75, 75 };
};

/*
Infinite, recursive background grid. Render thread only.

Like DepthBackdrop, nothing is stored per world position: the visible lines are re-derived from the camera every
frame, so the cost depends on the window size and the level count, never on the world size. Lines are drawn in
screen space, line_px wide and snapped to the pixel grid, so they stay crisp at any zoom.

As you zoom in, a finer level of sub-cells fades in inside every cell while the coarsest level fades out (see
grid_levels.h for the maths), down to max_depth subdivisions, or without limit if that is -1. Zooming out, the whole
grid fades away between fade_start_zoom and fade_end_zoom and is skipped entirely beyond that. Vertices are only
rebuilt when the camera, window or settings change.
*/
class InfiniteGrid
{
	struct Key
	{
		sf::Vector2u        size{};
		sf::Vector2f        center{};
		float               zoom = 0.f;
		grid_levels::Params params{};
		sf::Color           color{};
		int                 thickness = 1;

		float rotation = 0.f;


		bool operator==(const Key&) const = default;
	};

	std::vector<sf::Vertex> m_vertices_{};
	sf::View                m_pixel_view_{};
	Key                     m_key_{};
	bool                    m_has_key_ = false;

public:
	// Rebuilds the vertex list if anything changed since the last call. Cheap when disabled or unchanged.
	void update(sf::Vector2u window_size, sf::Vector2f camera_center, float zoom, float rotation_degrees = 0.f);

	// Convenience: reads the camera from the target's current view (zoom = pixels per world unit).
	void update(const sf::RenderTarget& target);

	void draw(sf::RenderTarget& target) const;
};

// Call from inside any tab's draw()
void draw_grid_ui();