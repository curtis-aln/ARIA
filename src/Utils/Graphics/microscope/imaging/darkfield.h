#pragma once

#include "../core/imaging_style.h"


struct DarkfieldParams
{
	float rim_gain = 2.2f;
	float body_gain = 0.35f;
	float glow_gain = 0.35f;
	float hue_keep = 0.25f;                       // how much of the original hue survives the cool ramp
	Rgb   c0{ 0.05f, 0.12f, 0.35f };              // ramp stops at 0.35 / 0.75 / 1.0
	Rgb   c1{ 0.55f, 0.78f, 1.00f };
	Rgb   c2{ 1.00f, 1.00f, 1.00f };
};


// L = luma of the pixel, ring = mean luma of its neighbourhood (the 12-tap disc in the shader).
[[nodiscard]] inline float darkfield_value(const float L, const float ring, const DarkfieldParams& p)
{
	const float rim = std::max(L - ring, 0.f) * p.rim_gain;   // stands out from its surroundings
	const float body = L * p.body_gain;                       // interiors muted
	const float glow = ring * p.glow_gain;                    // soft bloom
	return std::clamp(body + rim + glow, 0.f, 1.f);
}

