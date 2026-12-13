#pragma once

#include <imgui.h>

// Defaults live in one place so "Reset" and the presets can never drift from the initial values.
// The scene is dark with bright additive highlights, so everything here is meant to be subtle:
// if the effect is obvious on a still screenshot, it is too strong.
namespace lens_defaults
{
	inline constexpr float k_chromatic_px = 2.0f;
	inline constexpr float k_illum_gradient = 0.06f;
	inline constexpr float k_illum_breathing = 0.015f;
	inline constexpr float k_grain = 0.032f;
	inline constexpr float k_grain_size_px = 1.5f;
}

// User-facing knobs for the lens look. Render thread only (written by the UI, read by PostFx).
// The vignette is deliberately not here: it already exists as PostFxSettings::vignette_*.
struct LensSettings
{
	inline static bool  enabled = true;               // master switch for everything below

	inline static float chromatic_px = lens_defaults::k_chromatic_px;         // red/blue split at the screen corner, px (0 = off)
	inline static float illum_gradient = lens_defaults::k_illum_gradient;     // one side of the field is dimmer than the other, 0..1
	inline static float illum_breathing = lens_defaults::k_illum_breathing;   // slow overall brightness drift, 0..1
	inline static float grain = lens_defaults::k_grain;                       // sensor noise, strongest in the shadows (0 = off)
	inline static float grain_size_px = lens_defaults::k_grain_size_px;       // size of one grain, in screen pixels

	static void set(const float chromatic, const float gradient, const float breathing, const float grain_amount, const float grain_size)
	{
		chromatic_px = chromatic;
		illum_gradient = gradient;
		illum_breathing = breathing;
		grain = grain_amount;
		grain_size_px = grain_size;
	}

	static void reset()
	{
		set(lens_defaults::k_chromatic_px, lens_defaults::k_illum_gradient, lens_defaults::k_illum_breathing,
			lens_defaults::k_grain, lens_defaults::k_grain_size_px);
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
		S::set(5.f, 0.15f, 0.03f, 0.12f, 2.f);
	tip("An old, slightly worn lens. Good for checking what each effect does.");
	ImGui::SameLine();
	if (ImGui::SmallButton("All off"))
		S::set(0.f, 0.f, 0.f, 0.f, S::grain_size_px);
	tip("Zero every strength below, keeping the switch on.");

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

	if (ImGui::SmallButton("Reset lens settings"))
		S::reset();

	ImGui::EndDisabled();
}