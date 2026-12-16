#pragma once

#include <algorithm>
#include <cmath>
#include <vector>

#include <SFML/System/Vector2.hpp>

#include "soft_body_settings.h"
#include "soft_body_types.h"

namespace soft_body
{
	inline constexpr float k_pi = 3.14159265f;

	[[nodiscard]] inline float smoothstep(const float edge_low, const float edge_high, const float x)
	{
		const float t = std::clamp((x - edge_low) / std::max(edge_high - edge_low, 1e-6f), 0.f, 1.f);
		return t * t * (3.f - 2.f * t);
	}

	// Smooth minimum: like min(a, b) but rounds the corner over `blend_width`.
	[[nodiscard]] inline float smooth_min(const float a, const float b, const float blend_width)
	{
		if (blend_width <= 0.f)
			return std::min(a, b);
		const float h = std::max(blend_width - std::abs(a - b), 0.f) / blend_width;
		return std::min(a, b) - h * h * blend_width * 0.25f;
	}

	// 0 when the cell is too small on screen to deform, 1 when large enough for the full effect.
	[[nodiscard]] inline float screen_fade(const float radius_world, const float zoom)
	{
		return smoothstep(SoftBodySettings::fade_start_px, SoftBodySettings::fade_full_px, radius_world * zoom);
	}

	// Limits both principal stretches of the matrix. The interior shift is left alone.
	inline void clamp_principal_stretches(CellDeformation& d, const float lowest, const float highest)
	{
		const float mean = 0.5f * (d.xx + d.yy);
		const float half_diff = 0.5f * (d.xx - d.yy);
		const float spread = std::sqrt(half_diff * half_diff + d.xy * d.xy);
		const float stretch_a = mean + spread, stretch_b = mean - spread;
		if (stretch_a <= highest && stretch_b >= lowest)
			return;

		const float clamped_a = std::clamp(stretch_a, lowest, highest);
		const float clamped_b = std::clamp(stretch_b, lowest, highest);
		const float new_mean = 0.5f * (clamped_a + clamped_b);
		const float new_spread = 0.5f * (clamped_a - clamped_b);
		if (spread < 1e-8f)
		{
			d.xx = d.yy = new_mean;
			d.xy = 0.f;
			return;
		}
		const float scale = new_spread / spread;
		d.xx = new_mean + scale * half_diff;
		d.yy = new_mean - scale * half_diff;
		d.xy *= scale;
	}

	// Unit directions of a fan ring. Only 12, 16 and 24 points exist (fewer would clip the halo, see the plan).
	[[nodiscard]] inline const std::vector<sf::Vector2f>& ring_directions(const int point_count)
	{
		const auto make = [](const int count)
			{
				std::vector<sf::Vector2f> dirs(static_cast<size_t>(count));
				for (int k = 0; k < count; ++k)
				{
					const float angle = 2.f * k_pi * static_cast<float>(k) / static_cast<float>(count);
					dirs[static_cast<size_t>(k)] = { std::cos(angle), std::sin(angle) };
				}
				return dirs;
			};
		static const std::vector<sf::Vector2f> ring12 = make(12), ring16 = make(16), ring24 = make(24);
		return point_count == 12 ? ring12 : (point_count == 16 ? ring16 : ring24);
	}
}