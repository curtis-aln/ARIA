#pragma once

#include <cstddef>

// Render thread only, like CellLookSettings. Edited directly by draw_soft_body_ui().
struct SoftBodySettings
{
	inline static bool  enabled = true;

	// level of detail, by on-screen radius in pixels
	inline static float fade_start_px = 2.5f;         // below this nothing deforms (was 5)
	inline static float fade_full_px = 9.f;           // from here on the full effect applies (was 18)


	// stretch along the velocity (stateless)
	inline static float max_stretch = 0.35f;
	inline static float stretch_speed_min = 0.02f;    // speed / radius where stretch starts
	inline static float stretch_speed_full = 0.30f;   // speed / radius where stretch is maximal
	inline static float volume_preservation = 1.f;    // 1 = area preserving
	inline static float rim_slide_scale = 0.5f;       // membrane slide while soft bodies are on (1 = old look)

	// jelly: the interior lags behind the membrane when the velocity changes
	inline static float jelly_impulse = 2.5f;         // kick per velocity change, relative to stretch_speed_full
	inline static float jelly_spring = 120.f;         // 1/s^2
	inline static float jelly_damping = 8.f;          // below 2 * sqrt(spring) it overshoots
	inline static float jelly_max_lag = 0.30f;        // in radii
	inline static float interior_shift = 0.5f;        // how far the interior slides against the rim, fraction of the lag
	inline static float mass_exponent = 1.f;          // 0 = all cells respond alike, 1 = mass ~ radius^2

	// contact squish: touching cells press flat against each other
	inline static bool  contact_squish_enabled = true;
	inline static float contact_min_px = 11.f;        // cells smaller than this on screen never squish (was 22)
	inline static float contact_skin = 0.108f;        // gap left between pressed faces, fraction of the radii sum
	inline static float max_flatten = 0.40f;          // max flattening, fraction of the radius
	inline static float side_bulge = 0.35f;
	inline static float corner_smoothing = 0.072f;    // blend width where two flat faces meet
	inline static float pressure_tint = 0.6f;         // extra light / absorption on pressed edges
	inline static int   max_squished_cells = 5000;


	// budget governor
	inline static bool  budget_governor_enabled = true;
	inline static float frame_budget_ms = 3.f;        // for the whole render_protozoa call (CPU side)
	inline static float quality = 1.f;                // 1 = full, scales the squished cell cap, below 0.05 squish is off
};

// Readouts for the UI, written by the solver and the governor.
struct SoftBodyStats
{
	inline static float  fastest_speed_ratio = 0.f;   // speed / radius
	inline static size_t stretched_cells = 0;
	inline static size_t squished_cells = 0;
	inline static float  smoothed_frame_ms = 0.f;
};