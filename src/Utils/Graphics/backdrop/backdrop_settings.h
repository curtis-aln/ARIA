#pragma once

#include <array>

#include "backdrop_atlas.h"

// User-facing knobs. Render thread only (written by the UI, read by DepthBackdrop), like PostFxSettings.
struct BackdropSettings
{
	inline static bool  enabled = true;
	inline static bool  foreground = true;   // faint out-of-focus particles passing in front of the world
	inline static bool  animate = true;      // drift, wobble, breathing and the colour tide
	inline static float intensity = 2.5f;     // overall brightness
	inline static float density = 2.f;       // how many sprites per layer
	inline static float drift_speed = 0.5f;   // speed of the slow current
	inline static float parallax = 0.5f;      // 0 = layers move with the world (flat), 1 = as designed
};

// One parallax layer. Member order matters for the designated initialisers below.
struct BackdropLayer
{
	float depth;                  // pan speed relative to the world plane: < 1 is behind it, > 1 in front
	float target_px;              // preferred on-screen tile spacing; the layer re-tiles itself to hold this
	float occupancy;              // chance that a slot in a tile holds a sprite
	int   per_tile;               // sprite slots per tile
	float size_min, size_max;     // sprite size as a fraction of the tile
	float alpha;                  // peak additive alpha
	float fog;                    // 0 = pale accent tints, 1 = the preset's own colour
	float soft_chance;            // chance a sprite uses the soft (out of focus) variant
	float drift_px;               // current speed in screen pixels per second
	float wobble;                 // per-sprite wander, in tiles
	std::array<float, k_backdrop_shape_count> shape_weight; // Speck, Disc, Ring, Ghost, Wisp
};

inline constexpr int k_backdrop_layer_count = 4;
inline constexpr int k_backdrop_total_layers = k_backdrop_layer_count + 1; // plus the foreground

// Far to near. The nearer a layer is to the world plane, the sharper it is.
inline constexpr std::array<BackdropLayer, k_backdrop_layer_count> k_backdrop_layers{ {
	// haze: huge soft mottling of the medium
	{ .depth = 0.10f, .target_px = 560.f, .occupancy = 0.50f, .per_tile = 1, .size_min = 1.4f, .size_max = 2.6f,
	  .alpha = 0.07f, .fog = 0.85f, .soft_chance = 1.00f, .drift_px = 3.f, .wobble = 0.05f,
	  .shape_weight = { 0.f, 1.f, 0.f, 0.f, 0.f } },

	// debris: fine suspended specks
	{ .depth = 0.26f, .target_px = 130.f, .occupancy = 0.55f, .per_tile = 2, .size_min = 0.04f, .size_max = 0.16f,
	  .alpha = 0.30f, .fog = 0.35f, .soft_chance = 0.55f, .drift_px = 7.f, .wobble = 0.12f,
	  .shape_weight = { 0.75f, 0.25f, 0.f, 0.f, 0.f } },

	// spores: out of focus rings and discs
	{ .depth = 0.46f, .target_px = 270.f, .occupancy = 0.42f, .per_tile = 1, .size_min = 0.22f, .size_max = 0.65f,
	  .alpha = 0.13f, .fog = 0.55f, .soft_chance = 0.80f, .drift_px = 10.f, .wobble = 0.10f,
	  .shape_weight = { 0.f, 0.25f, 0.50f, 0.25f, 0.f } },

	// microbes: ghost cells and membrane threads, nearest the focus plane
	{ .depth = 0.72f, .target_px = 360.f, .occupancy = 0.34f, .per_tile = 1, .size_min = 0.18f, .size_max = 0.48f,
	  .alpha = 0.14f, .fog = 0.25f, .soft_chance = 0.35f, .drift_px = 14.f, .wobble = 0.08f,
	  .shape_weight = { 0.f, 0.f, 0.20f, 0.45f, 0.35f } },
} };

// Drawn over the world: very large, very faint and very out of focus.
inline constexpr BackdropLayer k_backdrop_foreground{
	.depth = 1.45f, .target_px = 800.f, .occupancy = 0.20f, .per_tile = 1, .size_min = 0.35f, .size_max = 0.90f,
	.alpha = 0.045f, .fog = 0.60f, .soft_chance = 1.00f, .drift_px = 26.f, .wobble = 0.07f,
	.shape_weight = { 0.f, 0.70f, 0.30f, 0.f, 0.f } };
