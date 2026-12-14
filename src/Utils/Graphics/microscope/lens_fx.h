#pragma once

#include <algorithm>
#include <imgui.h>

#include "lens_focus.h"

// Defaults live in one place so "Reset" and the presets can never drift from the initial values.
// The scene is dark with bright additive highlights, so everything here is meant to be subtle:
// if the effect is obvious on a still screenshot, it is too strong.
namespace lens_defaults
{
	// post pass
	inline constexpr float k_chromatic_px = 2.0f;
	inline constexpr float k_illum_gradient = 0.06f;
	inline constexpr float k_illum_breathing = 0.015f;
	inline constexpr float k_grain = 0.05f;
	inline constexpr float k_grain_size_px = 1.5f;

	inline constexpr float k_world_blur_strength = 1.0f;

	// focus
	inline constexpr float k_dof_width = 1.0f;
	inline constexpr float k_focus_kick = 1.0f;
	inline constexpr float k_focus_settle_s = 0.35f;
	inline constexpr float k_bokeh_growth = 0.6f;
}

// User-facing knobs for the lens look. Render thread only (written by the UI, read by PostFx,
// DepthBackdrop and LensFocus).
// The vignette is deliberately not here: it already exists as PostFxSettings::vignette_*.
struct LensSettings
{
	inline static bool  enabled = true;               // master switch for everything below, focus included

	// post pass
	inline static float chromatic_px = lens_defaults::k_chromatic_px;         // red/blue split at the screen corner, px (0 = off)
	inline static float illum_gradient = lens_defaults::k_illum_gradient;     // one side of the field is dimmer than the other, 0..1
	inline static float illum_breathing = lens_defaults::k_illum_breathing;   // slow overall brightness drift, 0..1
	inline static float grain = lens_defaults::k_grain;                       // sensor noise, strongest in the shadows (0 = off)
	inline static float grain_size_px = lens_defaults::k_grain_size_px;       // size of one grain, in screen pixels

	// focus
	inline static bool  depth_of_field = true;        // backdrop layers defocus by distance from the focus plane
	inline static bool  focus_pull = true;            // zooming throws the focus off, then it settles
	inline static float dof_width = lens_defaults::k_dof_width;               // depth distance (log) at which a layer is fully defocused
	inline static float focus_kick = lens_defaults::k_focus_kick;             // how hard a zoom change throws the focus
	inline static float focus_settle_s = lens_defaults::k_focus_settle_s;     // time constant of the return to focus
	inline static float bokeh_growth = lens_defaults::k_bokeh_growth;         // how much a more defocused sprite grows (0.6 = +60%)

	inline static bool  world_blur = true;            // a focus pull also blurs the world (cells, food)
	inline static float world_blur_strength = lens_defaults::k_world_blur_strength;  // 0..2 multiplier

	static void set(const float chromatic, const float gradient, const float breathing, const float grain_amount, const float grain_size)
	{
		chromatic_px = chromatic;
		illum_gradient = gradient;
		illum_breathing = breathing;
		grain = grain_amount;
		grain_size_px = grain_size;
	}

	static void set_focus(const bool dof, const bool pull, const float width, const float kick, const float settle, const float growth)
	{
		depth_of_field = dof;
		focus_pull = pull;
		dof_width = width;
		focus_kick = kick;
		focus_settle_s = settle;
		bokeh_growth = growth;
	}

	static void reset()
	{
		set(lens_defaults::k_chromatic_px, lens_defaults::k_illum_gradient, lens_defaults::k_illum_breathing,
			lens_defaults::k_grain, lens_defaults::k_grain_size_px);
		set_focus(true, true, lens_defaults::k_dof_width, lens_defaults::k_focus_kick,
			lens_defaults::k_focus_settle_s, lens_defaults::k_bokeh_growth);

		world_blur = true;
		world_blur_strength = lens_defaults::k_world_blur_strength;
	}
};

// Owns the focus-pull state and feeds it from LensSettings. Render thread only.
class LensFocus
{
	lens_focus::State  state_{};
	lens_focus::Params params_{};

public:
	// Call once per frame with the camera zoom, even on frames where the world is not drawn, so a pause
	// never turns into one big jump. Returns the depth the lens is focused at: 1 is the world plane
	// (nothing thrown out of focus), larger is in front of it, smaller is behind it.
	float update(const float zoom, const float dt)
	{
		using L = LensSettings;
		params_.dof_width = std::max(L::dof_width, 0.05f);
		params_.settle_seconds = std::max(L::focus_settle_s, 0.01f);
		// With the pull off the kick is zero, so any leftover offset eases back to 0 instead of snapping.
		params_.kick = (L::enabled && L::focus_pull) ? std::max(L::focus_kick, 0.f) : 0.f;

		lens_focus::update(state_, params_, zoom, dt);
		return lens_focus::focus_depth(state_, params_);
	}

	void kick(const float amount)
	{
		if (!std::isfinite(amount))
			return;
		const float limit = std::max(params_.max_offset, 0.f);
		state_.offset = std::clamp(state_.offset + amount, -limit, limit);
	}

		// Blur amount for the whole frame during a focus pull: 0 = sharp, 1 = full world_blur strength.
	// Zero when lens effects, depth of field or world blur is off. Can exceed 1 if strength is above 1.
	[[nodiscard]] float world_defocus() const
	{
		using L = LensSettings;
		if (!L::enabled || !L::depth_of_field || !L::world_blur)
			return 0.f;
		return lens_focus::world_defocus(state_, params_) * std::max(L::world_blur_strength, 0.f);
	}
};