#pragma once

#include <SFML/System/Vector2.hpp>
#include <algorithm>
#include <cmath>

// User-facing knobs for the plate view. Render thread only.
struct PlateSettings
{
	inline static bool  enabled = false;
	inline static float angle_deg = 35.f;   // 15 to 45
};

// The maths of the tilted view. s = screen pixel from the window centre (y down),
// q = flat camera pixel from the camera centre. The far side of the plane is at the top.
namespace plate
{
	struct Projection
	{
		float sin_t = 0.f;
		float cos_t = 1.f;
		float dist = 1.f;   // eye distance in pixels

		[[nodiscard]] static Projection make(const float tilt_deg, const float window_height)
		{
			const float t = tilt_deg * 0.0174532925f;
			return { std::sin(t), std::cos(t), 0.5f * window_height / std::tan(17.5f * 0.0174532925f) };
		}

		[[nodiscard]] sf::Vector2f project(const sf::Vector2f q) const
		{
			const float k = dist / (dist - q.y * sin_t);
			return { k * q.x, k * q.y * cos_t };
		}

		[[nodiscard]] sf::Vector2f unproject(const sf::Vector2f s) const
		{
			// clamped, so a point above the horizon (cursor far above the window) cannot blow up
			const float qy = s.y * dist / std::max(dist * cos_t + s.y * sin_t, 0.05f * dist);
			return { s.x * (dist - qy * sin_t) / dist, qy };
		}
	};

	// The part of the flat world that the tilted screen can see
	struct FlatArea
	{
		sf::Vector2f size;       // flat pixels
		float        offset_y;   // q.y of the middle of the area
	};

	[[nodiscard]] inline FlatArea flat_area(const float tilt_deg, const sf::Vector2u window)
	{
		const float half_w = 0.5f * static_cast<float>(window.x);
		const float half_h = 0.5f * static_cast<float>(window.y);
		const Projection p = Projection::make(tilt_deg, static_cast<float>(window.y));

		const float top = p.unproject({ 0.f, -half_h }).y;
		const float bottom = std::max(p.unproject({ 0.f, half_h }).y, half_h);   // small tilts need the full half height
		const float half_width = half_w * (p.dist - top * p.sin_t) / p.dist;

		return { { 2.f * half_width, bottom - top }, 0.5f * (top + bottom) };
	}
}