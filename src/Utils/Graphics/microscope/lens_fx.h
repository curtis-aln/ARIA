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

// Call from inside any tab's draw()
inline void draw_lens_ui()
{
	using S = LensSettings;

	const auto tip = [](const char* text)
		{
			if (ImGui::IsItemHovered())
				ImGui::SetTooltip("%s", text);
		};

	ImGui::SeparatorText("Lens");
	ImGui::Checkbox("Lens effects", &S::enabled);
	tip("Master switch. Off = the image is exactly what it was before these effects existed.");

	ImGui::BeginDisabled(!S::enabled);

	if (ImGui::SmallButton("Subtle"))
		S::reset();
	tip("The default look. Barely noticeable on a still frame.");
	ImGui::SameLine();
	if (ImGui::SmallButton("Pronounced"))
	{
		S::set(5.f, 0.15f, 0.03f, 0.12f, 2.f);
		S::set_focus(true, true, 0.7f, 1.8f, 0.5f, 1.0f);

		S::world_blur = true;
		S::world_blur_strength = 1.5f;
	}
	tip("An old, slightly worn lens with a shallow depth of field. Good for checking what each effect does.");
	ImGui::SameLine();
	if (ImGui::SmallButton("All off"))
	{
		S::set(0.f, 0.f, 0.f, 0.f, S::grain_size_px);
		S::depth_of_field = false;
		S::focus_pull = false;
		S::world_blur = false;
	}
	tip("Zero every strength and turn the focus effects off, keeping the switch on.");

	ImGui::SeparatorText("Chromatic aberration");
	ImGui::SliderFloat("Colour fringe (px)", &S::chromatic_px, 0.f, 8.f, "%.1f");
	tip("Red and blue are pushed apart toward the edges. Zero on the centre line, this many pixels at the corners.");

	ImGui::SeparatorText("Illumination");
	ImGui::SliderFloat("Uneven lighting", &S::illum_gradient, 0.f, 0.3f, "%.3f");
	tip("One side of the field is dimmer than the other, and the bright side slowly rotates around the screen.");
	ImGui::SliderFloat("Brightness drift", &S::illum_breathing, 0.f, 0.05f, "%.3f");
	tip("The whole image slowly brightens and dims, like a lamp that is not perfectly steady.");

	ImGui::SeparatorText("Film grain");
	ImGui::SliderFloat("Grain", &S::grain, 0.f, 0.3f, "%.3f");
	tip("Per-frame sensor noise. Stronger in dark areas, fades out in bright ones.");
	ImGui::BeginDisabled(S::grain <= 0.f);
	ImGui::SliderFloat("Grain size (px)", &S::grain_size_px, 1.f, 4.f, "%.1f");
	ImGui::EndDisabled();

	ImGui::SeparatorText("Depth of field");
	ImGui::Checkbox("Defocus backdrop layers", &S::depth_of_field);
	tip("Layers behind or in front of the focus plane go soft; the layer at the focus plane is sharp.\nOff = each sprite keeps a fixed look.");
	ImGui::BeginDisabled(!S::depth_of_field);
	ImGui::SliderFloat("Focus depth range", &S::dof_width, 0.2f, 3.f, "%.2f");
	tip("How far from the focus plane a layer can be before it is fully out of focus.\nSmall = shallow focus, big = almost everything stays sharp.");
	ImGui::SliderFloat("Bokeh growth", &S::bokeh_growth, 0.f, 2.f, "%.2f");
	tip("Sprites that are more out of focus than usual grow bigger and fainter, like real out-of-focus highlights.");
	ImGui::EndDisabled();

	ImGui::Checkbox("Blur the world too", &S::world_blur);
	tip("A focus pull also blurs cells and food, not just the backdrop. Off = only the backdrop reacts.");
	ImGui::BeginDisabled(!S::world_blur);
	ImGui::SliderFloat("World blur", &S::world_blur_strength, 0.f, 2.f, "%.2f");
	tip("How strongly the whole image softens while the focus is thrown off.\nHow far the focus has to be thrown is set by Focus depth range (smaller = blurrier sooner).");
	ImGui::EndDisabled();

	ImGui::SeparatorText("Focus pull");
	ImGui::Checkbox("Focus drifts when zooming", &S::focus_pull);
	tip("Zooming throws the focus off, then it settles back, so layers briefly drift out of and back into focus.");
	ImGui::BeginDisabled(!S::focus_pull);
	ImGui::SliderFloat("Pull strength", &S::focus_kick, 0.f, 3.f, "%.2f");
	tip("How hard a zoom throws the focus off. Raise it if the effect is too subtle to notice.");
	ImGui::SliderFloat("Settle time (s)", &S::focus_settle_s, 0.05f, 2.f, "%.2f");
	tip("How long the focus takes to return after you stop zooming.");
	ImGui::EndDisabled();
	if (S::focus_pull && !S::depth_of_field)
		ImGui::TextDisabled("Focus pull only shows when depth of field is on.");

	ImGui::Spacing();
	if (ImGui::SmallButton("Reset lens settings"))
		S::reset();

	ImGui::EndDisabled();
}