#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

#include "backdrop_hash.h"

namespace backdrop
{
	// Random value in [0, 1) at an integer lattice point, the same on every run.
	[[nodiscard]] inline float lattice_value(const std::int64_t x, const std::int64_t y, const std::uint64_t salt)
	{
		std::uint64_t h = backdrop_hash::mix(salt ^ static_cast<std::uint64_t>(x));
		h = backdrop_hash::mix(h ^ static_cast<std::uint64_t>(y));
		return static_cast<float>(h >> 40) * (1.f / 16777216.f);
	}

	// Smooth value noise in [0, 1].
	[[nodiscard]] inline float value_noise(const double x, const double y, const std::uint64_t salt)
	{
		const double fx = std::floor(x), fy = std::floor(y);
		const auto ix = static_cast<std::int64_t>(fx), iy = static_cast<std::int64_t>(fy);
		const auto fade = [](const double t) { return static_cast<float>(t * t * (3.0 - 2.0 * t)); };
		const float u = fade(x - fx), v = fade(y - fy);

		const float a = lattice_value(ix, iy, salt), b = lattice_value(ix + 1, iy, salt);
		const float c = lattice_value(ix, iy + 1, salt), d = lattice_value(ix + 1, iy + 1, salt);
		return (a + (b - a) * u) + ((c + (d - c) * u) - (a + (b - a) * u)) * v;
	}

	// Multiplier for the chance that a tile slot holds a sprite. Patches and voids in tile units, so on-screen
	// size stays constant while zooming; each layer and octave has its own pattern. 1 everywhere when patchiness is 0.
	[[nodiscard]] inline float patch_factor(const std::int64_t tx, const std::int64_t ty, const int layer,
		const int octave, const float patch_scale, const float patchiness)
	{
		const std::uint64_t salt = backdrop_hash::mix(0x517cc1b727220a95ull
			+ static_cast<std::uint64_t>(layer) * 131ull + static_cast<std::uint64_t>(static_cast<std::int64_t>(octave)) * 7919ull);

		const double x = static_cast<double>(tx) + 0.5, y = static_cast<double>(ty) + 0.5;
		const double s = std::max(patch_scale, 1.f);
		const float coarse = value_noise(x / s, y / s, salt);
		const float fine = value_noise(x / (s * 0.37), y / (s * 0.37), salt ^ 0xa5a5a5a5ull);
		const float n = 0.65f * coarse + 0.35f * fine;

		const float t = std::clamp((n - 0.32f) / 0.36f, 0.f, 1.f);
		const float shaped = 1.7f * t * t * (3.f - 2.f * t);   // mean stays near 0.85, so density holds roughly
		return 1.f + (shaped - 1.f) * patchiness;
	}
}