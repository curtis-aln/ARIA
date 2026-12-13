#pragma once
#include "../random.h"
#include <SFML/Graphics/Color.hpp>

#include <algorithm> 
#include <cmath>
#include <cstdint>


// ================================================================
// Settings
// ================================================================

struct ColorMutationSettings
{
	// Hue mutation scale — multiplied by mutation_rate to get degrees
	// Default gives ~20deg shift at mutation_rate=0.002
	float hue_mutation = 10000.f;

	// Soft biological palette bounds
	float hue_min = 20.f;
	float hue_max = 320.f;
	float saturation_min = 0.25f;
	float saturation_max = 0.75f;
	float lightness_min = 0.35f;
	float lightness_max = 0.70f;

	// How strongly values are pulled back into range [0,1]
	float saturation_softness = 0.20f;
	float lightness_softness = 0.20f;

	float hue_softness = 0.20f;
};


// ================================================================
// HSL type
// ================================================================

struct HSL
{
	float h; // [0, 360)
	float s; // [0, 1]
	float l; // [0, 1]
};


// ================================================================
// Helpers
// ================================================================

// Pulls values gently back into range without killing exploration.
// Values outside [min, max] are nudged inward proportional to softness.
inline float soften_clamp(const float value,
	const float min_value,
	const float max_value,
	const float softness = 0.15f)
{
	if (value < min_value) return min_value + (value - min_value) * softness;
	if (value > max_value) return max_value + (value - max_value) * softness;
	return value;
}


inline HSL rgb_to_hsl(const sf::Color& c)
{
	const float r = c.r / 255.f;
	const float g = c.g / 255.f;
	const float b = c.b / 255.f;

	const float mx = std::max({ r, g, b });
	const float mn = std::min({ r, g, b });
	const float chroma = mx - mn;

	const float l = 0.5f * (mx + mn);
	const float s = (chroma < 1e-6f) ? 0.f
		: chroma / (1.f - std::abs(2.f * l - 1.f));

	float h = 0.f;
	if (chroma > 1e-6f)
	{
		if (mx == r) h = 60.f * std::fmod((g - b) / chroma, 6.f);
		else if (mx == g) h = 60.f * ((b - r) / chroma + 2.f);
		else              h = 60.f * ((r - g) / chroma + 4.f);

		if (h < 0.f) h += 360.f;
	}

	return { h, s, l };
}


inline sf::Color hsl_to_rgb(const HSL& hsl, const std::uint8_t alpha)
{
	auto to_byte = [](float v) 
	{ 
		return static_cast<std::uint8_t>(std::clamp(v, 0.f, 1.f) * 255.f + 0.5f); 
	};

	const float c = (1.f - std::abs(2.f * hsl.l - 1.f)) * hsl.s;
	const float hp = hsl.h / 60.f;
	const float x = c * (1.f - std::abs(std::fmod(hp, 2.f) - 1.f));
	float r = 0.f, g = 0.f, b = 0.f;
	switch (static_cast<int>(hp))
	{
	case 0:  r = c; g = x; break;
	case 1:  r = x; g = c; break;
	case 2:  g = c; b = x; break;
	case 3:  g = x; b = c; break;
	case 4:  r = x; b = c; break;
	default: r = c; b = x; break;
	}
	const float m = hsl.l - c * 0.5f;

	return { to_byte(r + m), to_byte(g + m), to_byte(b + m), alpha };
}


// ================================================================
// Mutation
// ================================================================

inline sf::Color mutate_color(const sf::Color& input_color,
	const float mutation_rate = 0.002f,
	const ColorMutationSettings& settings = {})
{
	HSL hsl = rgb_to_hsl(input_color);

	// Grey inputs have no meaningful hue: pick one inside the palette, not 0..360
	if (hsl.s < 1e-4f)
		hsl.h = Random::rand_range(settings.hue_min, settings.hue_max);

	// Mutate in perceptual HSL space
	hsl.h += Random::rand_range(-settings.hue_mutation * mutation_rate,
		settings.hue_mutation * mutation_rate);
	hsl.s += Random::rand_range(-mutation_rate, mutation_rate);
	hsl.l += Random::rand_range(-mutation_rate, mutation_rate);

	// No wrap: the palette is an interval (20..320), not a circle. Wrapping would
	// teleport a hue across the excluded 320..20 gap.
	hsl.h = soften_clamp(hsl.h, settings.hue_min, settings.hue_max, settings.hue_softness);
	hsl.h = std::clamp(hsl.h, 0.f, 359.99f);   // safety only; keeps hsl_to_rgb's sector math valid

	// Soft-clamp S/L to biological range, then hard-clamp for safety
	hsl.s = soften_clamp(hsl.s, settings.saturation_min, settings.saturation_max, settings.saturation_softness);
	hsl.l = soften_clamp(hsl.l, settings.lightness_min, settings.lightness_max, settings.lightness_softness);
	hsl.s = std::clamp(hsl.s, 0.f, 1.f);
	hsl.l = std::clamp(hsl.l, 0.f, 1.f);

	return hsl_to_rgb(hsl, input_color.a);
}