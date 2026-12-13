#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

// The maths of the infinite grid, with no SFML in it: which levels are visible at a zoom, how opaque each is,
// and which world lines each one draws.
//
// Level k has lines every base_spacing * subdivision^k world units. A window of `levels` consecutive levels is
// fully visible, with the finest one fading in as it grows past fine_px on screen and the coarsest fading out as
// it grows too large, so zooming in reveals a new level of sub-cells while the coarsest recedes.
//
// Every line of level k + 1 is also a line of level k. Each position is drawn exactly once, by the coarsest
// level that contains it, with the combined opacity of every visible level through it, so alpha never doubles
// up and never pops when a level is added or removed.
//
// Two limits keep it from running away. Zooming out, the whole grid fades to nothing between fade_start_zoom and
// fade_end_zoom. Zooming in, no level finer than max_depth subdivisions below level 0 is ever created; past that
// point the level window stops sliding, so the finest level simply grows on screen and nothing fades out.
namespace grid_levels
{
	inline constexpr int          k_max_levels = 8;
	inline constexpr std::int64_t k_max_lines_per_level = 4096;   // safety net for absurd settings

	struct Params
	{
		int    levels = 4;           // levels fully visible at once
		int    subdivision = 4;      // cells per axis each level splits into
		double base_spacing = 1.0;   // world units between the lines of level 0
		float  fine_px = 20.f;       // on-screen spacing at which the finest level is fully visible
		float  minor_alpha = 0.25f;  // opacity of the finest level
		float  major_alpha = 0.90f;  // opacity of the coarsest level
		int    max_depth = -1;       // finest level allowed is base_spacing / subdivision^max_depth; -1 = unlimited
		float  fade_start_zoom = 0.f;  // zoom (pixels per world unit) at which the far fade begins
		float  fade_end_zoom = 0.f;    // zoom at which the grid is fully gone; <= 0 disables the far fade

		bool operator==(const Params&) const = default;
	};

	struct Level
	{
		double spacing = 1.0;      // world units between lines
		float  alpha = 0.f;        // opacity of the lines this level draws
		bool   draws_all = false;  // the coarsest level also draws the lines no visible parent owns
	};

	struct Levels
	{
		std::array<Level, k_max_levels + 1> level{};   // finest first
		int count = 0;
		int subdivision = 2;
	};

	[[nodiscard]] inline float smoothstep(const float lo, const float hi, const float x)
	{
		const float t = std::clamp((x - lo) / (hi - lo), 0.f, 1.f);
		return t * t * (3.f - 2.f * t);
	}

	// 1 at or above fade_start_zoom, 0 at or below fade_end_zoom. Interpolated in log zoom, since zooming is multiplicative.
	[[nodiscard]] inline float far_fade(const double zoom, const Params& p)
	{
		if (!(p.fade_end_zoom > 0.f) || !(p.fade_start_zoom > p.fade_end_zoom))
			return 1.f;

		const double t = std::log(zoom / static_cast<double>(p.fade_end_zoom))
			/ std::log(static_cast<double>(p.fade_start_zoom) / static_cast<double>(p.fade_end_zoom));
		return smoothstep(0.f, 1.f, static_cast<float>(std::clamp(t, 0.0, 1.0)));
	}

	[[nodiscard]] inline Levels compute(const double zoom, const Params& p)
	{
		Levels out;
		if (!(zoom > 0.0) || !(p.base_spacing > 0.0) || !(p.fine_px > 0.f))
			return out;

		const float fade = far_fade(zoom, p);
		if (fade <= 0.f)
			return out;   // too far out: draw nothing at all

		const int levels = std::clamp(p.levels, 1, k_max_levels);
		out.subdivision = std::max(p.subdivision, 2);
		const auto sub = static_cast<double>(out.subdivision);

		// f is the (fractional) level whose lines are exactly fine_px apart on screen
		double f = std::log(static_cast<double>(p.fine_px) / (p.base_spacing * zoom)) / std::log(sub);
		if (p.max_depth >= 0)
			f = std::max(f, -static_cast<double>(p.max_depth));   // stop the window sliding finer; it is continuous at the clamp
		const int first = static_cast<int>(std::floor(f));
		const int last = static_cast<int>(std::ceil(f + levels)) - 1;

		float transparent = 1.f;   // product of (1 - alpha) over the finer levels
		for (int k = first; k <= last; ++k)
		{
			const auto d = static_cast<float>(static_cast<double>(k) - f);   // levels coarser than the finest full one
			const float weight = smoothstep(-1.f, 0.f, d) * (1.f - smoothstep(static_cast<float>(levels - 1), static_cast<float>(levels), d));
			if (weight <= 0.f)
				continue;

			const float t = levels > 1 ? std::clamp(d / static_cast<float>(levels - 1), 0.f, 1.f) : 1.f;
			transparent *= 1.f - weight * (p.minor_alpha + (p.major_alpha - p.minor_alpha) * t);
			out.level[static_cast<std::size_t>(out.count++)] = { p.base_spacing * std::pow(sub, k), (1.f - transparent) * fade, false };
		}

		if (out.count > 0)
			out.level[static_cast<std::size_t>(out.count - 1)].draws_all = true;
		return out;
	}

	// Calls emit(world_position, alpha) once for every line to draw along one axis between lo and hi (world units).
	template <typename Emit>
	void for_each_line(const Levels& levels, const double lo, const double hi, Emit&& emit)
	{
		for (int n = 0; n < levels.count; ++n)
		{
			const Level& level = levels.level[static_cast<std::size_t>(n)];
			const auto first = static_cast<std::int64_t>(std::floor(lo / level.spacing));
			const auto last = static_cast<std::int64_t>(std::ceil(hi / level.spacing));
			if (last - first > k_max_lines_per_level)
				continue;

			for (std::int64_t i = first; i <= last; ++i)
				if (level.draws_all || i % levels.subdivision != 0)
					emit(static_cast<double>(i) * level.spacing, level.alpha);
		}
	}
}