#pragma once

#include <SFML/Graphics/Color.hpp>
#include <SFML/System/Vector2.hpp>

#include "imaging/image_mode.h"

// User-facing knobs. Render thread only (written by the UI, read by the HUD), like PostFxSettings.
struct MicroscopeHudSettings
{
	inline static bool  enabled = true;
	inline static bool  show_scale_bar = true;
	inline static bool  show_magnification = true;

	// World units per micrometre. A typical cell is about 100 world units across and we want it to read
	// as about 10 um, so 100 / 10 = 10. Change this one number to rescale the whole instrument.
	inline static float units_per_um = 10.f;

	inline static float pixel_pitch_um = 254.f;   // physical size of one screen pixel (254 = 100 dpi)
	inline static float bar_min_px = 90.f;
	inline static float bar_max_px = 225.f;       // keep >= 2.5 x bar_min_px so a 1/2/5 bar always fits
	inline static int   corner = 2;               // 0 TL, 1 TR, 2 BL, 3 BR
	inline static float margin_px = 24.f;
	inline static bool  use_micro_sign = true;    // untick if the UI font shows "?" for the micro sign
	inline static sf::Color color{ 220, 235, 225, 200 };
};

// Draws into ImGui's background list, so ImGui windows stay on top of it.
// Call once per frame on the render thread, between the ImGui new-frame call and ImGui::SFML::Render.
void draw_microscope_hud(float zoom, sf::Vector2u window_size, const ImagingStyle& style = ImagingStyle{});
void draw_imaging_label(const ImagingStyle& style, sf::Vector2u window_size);

// Call from inside any tab's draw()
void draw_microscope_hud_ui();