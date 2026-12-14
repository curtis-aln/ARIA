#pragma once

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