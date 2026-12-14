#pragma once

#include "../core/imaging_style.h"

// ── fluorescence ─────────────────────────────────────────────────────────
	// Display colours of the emission filters.
inline constexpr Rgb k_cube_dapi{ 0.25f, 0.45f, 1.00f };
inline constexpr Rgb k_cube_fitc{ 0.20f, 1.00f, 0.45f };
inline constexpr Rgb k_cube_tritc{ 1.00f, 0.35f, 0.20f };
inline constexpr Rgb k_cube_cy5{ 1.00f, 0.20f, 0.85f };

struct HueSat { float h, s; };   // h in [0, 1), s in [0, 1]


[[nodiscard]] inline float fluor_signal(const float L, const float gain, const float gamma, const float bleach)
{
	return std::pow(std::max(L, 0.f), gamma) * gain * bleach;
}

// Hue windows -> channel weights. Always sums to 1: anything not claimed by a window (grey, white-hot
// highlights, unmatched hues) goes to channel 0, so bright cores never vanish and the result is continuous.
// Distances are circular, so there is no seam at the 0/1 hue wrap.
[[nodiscard]] inline std::array<float, 3> fluor_weights(const HueSat hs, const std::array<float, 3>& centre, const float width)
{
	const float gate = smoothstep(0.12f, 0.30f, hs.s);
	std::array<float, 3> w{};
	float sum = 0.f;
	for (std::size_t i = 0; i < 3; ++i)
	{
		float d = std::fabs(hs.h - centre[i]);
		d = std::min(d, 1.f - d);
		w[i] = (1.f - smoothstep(0.f, width, d)) * gate;
		sum += w[i];
	}
	if (sum > 1.f)
	{
		for (float& x : w)
			x /= sum;
		sum = 1.f;
	}
	w[0] += 1.f - sum;
	return w;
}
