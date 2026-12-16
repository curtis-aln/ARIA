#pragma once

// User-facing knobs. Render thread only (written by the UI, read by DepthBackdrop), like PostFxSettings.
// Every "medium", "motion", "instrument" and "dark objects" value at 0 gives the original look.
struct BackdropSettings
{
	inline static bool  enabled = true;
	inline static bool  foreground = true;   // faint out-of-focus particles passing in front of the world
	inline static bool  animate = true;      // drift, wobble, breathing and the colour tide
	inline static float intensity = 2.5f;     // overall brightness
	inline static float density = 2.f;       // how many sprites per layer
	inline static float drift_speed = 0.5f;   // speed of the slow current
	inline static float parallax = 0.5f;      // 0 = layers move with the world (flat), 1 = as designed

	// medium: clumps and voids
	inline static float patchiness = 0.6f;    // 0 = evenly scattered, 1 = strong patches and empty water
	inline static float patch_scale = 6.f;    // patch size, in tiles

	// motion
	inline static float jitter = 0.3f;        // Brownian jitter of the smallest sprites, 0 = off
	inline static float flow_shear = 0.5f;    // layers flow in different directions and speeds, 0 = all alike
	inline static float flow_swirl = 0.2f;    // slow currents that carry neighbouring sprites together
	inline static bool  align_to_flow = true; // thread-like sprites point along the current instead of spinning

	// dark objects that block light instead of adding it
	inline static float dark_objects = 0.5f;  // share of debris, bodies and threads that darken, 0 = off

	// instrument: fixed to the screen, not to the world
	inline static float lens_dirt = 0.0f;     // dust rings, smudges and hairs on the lens
	inline static float vignette = 0.4f;      // darker corners and slightly uneven illumination
};