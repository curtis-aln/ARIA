#pragma once

// ─────────────────────────────────────────────────────────────────────────────
//  WorldToggles
//  Owned by the main thread (ImGui writes, update thread reads).
//  Copied into SharedState each frame before the update thread reads it.
// ─────────────────────────────────────────────────────────────────────────────
struct WorldToggles
{
	bool debug_mode = false;  // show per-cell debug info
	bool paused = true;  // pause the simulation update loop

	// grids
	bool draw_collision_grid = false;  // render the bodies spatial hash grid
	bool draw_food_grid = false;  // render the food spatial hash grid
	bool draw_background_grid = true;

	// debugging
	bool m_tick_frame_time = false;  // whether to advance the simulation by one tick (for debugging)

	bool render_cells = true;  // whether to render cells
	bool render_food = true;   // whether to render food
	bool render_cells_matter = true; // whether to render cell matter

	// statistics
	bool track_statistics = true;   // gather per-frame statistics
	bool track_spatial_grids = false;  // gather spatial grid statistics each frame

	// physics
	bool run_physics_only = true;
	bool toggle_collisions = true;   // enable/disable cell collision handling
	bool central_gravity = true; // whether to apply a central gravity force to all entities

	// Mouse tool — written by UI, read by handle_left_click()
	bool  mouse_add_cells = true;
	bool  mouse_add_food = false;
	bool  mouse_rem_cells = true;
	bool  mouse_rem_food = false;

	bool show_influence_radius = false; // whether to show the influence radius of the mouse tool

	bool draw_world_border = false; // whether to render the circular world border
};
