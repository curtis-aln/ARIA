#pragma once

// Pure maths for the imaging modes (darkfield, fluorescence, phase contrast, stained brightfield).
// No SFML, no ImGui, so it can be tested with plain g++.
//
// Every function mirrors the GLSL planned for post_fx.h line by line. The shader cannot be run in a test,
// so this CPU version is the reference the shader is checked against: when the shader and this disagree,
// fix the shader.

#include <algorithm>
#include <array>
#include <cmath>

#include "../core/imaging_style.h"

#include "darkfield.h"
#include "fluorescence.h"
#include "phase_contrast.h"
#include "stain.h"
#include "style_resolve.h"


namespace imaging_mode
{
	// ── small helpers (GLSL equivalents) ─────────────────────────────────────

	[[nodiscard]] inline Rgb   add(const Rgb a, const Rgb b) { return { a.r + b.r, a.g + b.g, a.b + b.b }; }
	

	// The scene clear colour is subtracted first so "no light" is exactly zero (phase contrast, stained brightfield).
	[[nodiscard]] inline Rgb remove_background(const Rgb col, const Rgb bg)
	{
		return { std::max(col.r - bg.r, 0.f), std::max(col.g - bg.g, 0.f), std::max(col.b - bg.b, 0.f) };
	}

	[[nodiscard]] inline HueSat rgb_to_hue(const Rgb c)
	{
		const float mx = std::max({ c.r, c.g, c.b });
		const float mn = std::min({ c.r, c.g, c.b });
		const float d = mx - mn;
		if (d < 1e-6f)
			return { 0.f, 0.f };

		float h = 0.f;
		if (mx == c.r)      h = std::fmod((c.g - c.b) / d, 6.f);
		else if (mx == c.g) h = (c.b - c.r) / d + 2.f;
		else                h = (c.r - c.g) / d + 4.f;
		h /= 6.f;
		if (h < 0.f)
			h += 1.f;
		if (h >= 1.f)
			h -= 1.f;
		return { h, mx > 0.f ? d / mx : 0.f };
	}

	// Piecewise-linear ramp: black -> c0 at 0.35 -> c1 at 0.75 -> c2 at 1.
	inline constexpr float k_ramp_mid0 = 0.35f;
	inline constexpr float k_ramp_mid1 = 0.75f;

	[[nodiscard]] inline Rgb ramp3(float v, const Rgb c0, const Rgb c1, const Rgb c2)
	{
		v = std::clamp(v, 0.f, 1.f);
		if (v < k_ramp_mid0)
			return scale(c0, v / k_ramp_mid0);
		if (v < k_ramp_mid1)
			return mix(c0, c1, (v - k_ramp_mid0) / (k_ramp_mid1 - k_ramp_mid0));
		return mix(c1, c2, (v - k_ramp_mid1) / (1.f - k_ramp_mid1));
	}

	[[nodiscard]] inline Rgb darkfield_colour(const Rgb col, const float L, const float ring, const DarkfieldParams& p)
	{
		const float v = darkfield_value(L, ring, p);
		const Rgb tinted = ramp3(v, p.c0, p.c1, p.c2);
		const Rgb keep = scale(col, v / std::max(L, 0.001f));
		return clamp01(mix(tinted, keep, p.hue_keep));
	}

	// The three channels used by the Multi cube, in channel order.
	[[nodiscard]] inline std::array<Rgb, 3> multi_cube_colours() { return { k_cube_fitc, k_cube_dapi, k_cube_tritc }; }

	struct FluorParams
	{
		float gain = 1.6f;
		float gamma = 0.8f;
		float noise = 0.08f;
		bool  multichannel = false;
		std::array<Rgb, 3>   emit{ k_cube_fitc, k_cube_fitc, k_cube_fitc };   // c0..c2
		std::array<float, 3> hue_centre{ 0.33f, 0.62f, 0.00f };               // hue windows, in [0, 1)
		float hue_width = 0.1667f;                                            // about 60 degrees
	};

	// Photobleaching: 1 when fresh, decays with exposure, never below `floor`. tau <= 0 means bleaching is off.
	[[nodiscard]] inline float bleach_factor(const float exposure_s, const float tau, float floor)
	{
		if (!(tau > 0.f))
			return 1.f;
		floor = std::clamp(floor, 0.f, 1.f);
		return floor + (1.f - floor) * std::exp(-std::max(exposure_s, 0.f) / tau);
	}

	[[nodiscard]] inline Rgb cube_colour(const FluorCube cube)
	{
		switch (cube)
		{
		case FluorCube::DAPI:  return k_cube_dapi;
		case FluorCube::TRITC: return k_cube_tritc;
		case FluorCube::Cy5:   return k_cube_cy5;
		case FluorCube::FITC:
		case FluorCube::Multi: break;
		}
		return k_cube_fitc;
	}


	[[nodiscard]] inline StainParams make_stain_params(const Dye& d)
	{
		StainParams p;
		p.kA = stain_absorbance(d.a);
		p.kB = stain_absorbance(d.b);
		return p;
	}
	

	// noise_sample is a uniform random value in [-0.5, 0.5], the same hash the grain uses.
	[[nodiscard]] inline Rgb fluor_colour(const float L, const HueSat hs, const FluorParams& p, const float bleach, const float noise_sample)
	{
		const float sig = fluor_signal(L, p.gain, p.gamma, bleach);
		const std::array<float, 3> w = p.multichannel ? fluor_weights(hs, p.hue_centre, p.hue_width) : std::array<float, 3>{ 1.f, 0.f, 0.f };
		const Rgb emit = add(add(scale(p.emit[0], w[0]), scale(p.emit[1], w[1])), scale(p.emit[2], w[2]));
		// Shot noise grows with the square root of the signal; the small floor keeps dark areas alive.
		const float n = noise_sample * p.noise * std::sqrt(sig + 0.02f);
		return clamp01(scale(emit, sig + n));
	}

	
}