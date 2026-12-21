#pragma once

#include <SFML/System/Vector2.hpp>
#include <algorithm>
#include <cmath>

// A snapshot of the camera for code that draws in screen space and so cannot just use an sf::View. This is the one
// place the rotation convention lives. The view turns clockwise by rotation_deg (like sf::View), so
//   screen = R(-rotation) * (world - center) * zoom * depth + half_window
// depth is the parallax factor (1 = the world plane).
struct CameraFrame
{
	sf::Vector2<double> center{};
	sf::Vector2<double> half_window{};
	double zoom = 1.0;
	double cos_r = 1.0;
	double sin_r = 0.0;
	sf::Vector2<double> pivot{};   // target pixel where the camera centre lands

	[[nodiscard]] static CameraFrame make(const sf::Vector2u window_size, const sf::Vector2f center, const float zoom, const float rotation_deg)
	{
		const double r = static_cast<double>(rotation_deg) * 3.14159265358979323846 / 180.0;
		const sf::Vector2<double> half{ window_size.x * 0.5, window_size.y * 0.5 };
		return { { center.x, center.y }, half, zoom, std::cos(r), std::sin(r), half };
	}

	[[nodiscard]] bool is_upright() const { return std::abs(sin_r) < 1e-4 && cos_r > 0.0; }

	[[nodiscard]] sf::Vector2f to_screen(const double wx, const double wy, const double depth = 1.0) const
	{
		const double s = zoom * depth;
		const double dx = (wx - center.x) * s, dy = (wy - center.y) * s;
		return { static_cast<float>(cos_r * dx + sin_r * dy + pivot.x),
				 static_cast<float>(-sin_r * dx + cos_r * dy + pivot.y) };
	}

	// Half extents, in world units, of the axis-aligned world box that contains the whole screen at this depth
	[[nodiscard]] sf::Vector2<double> half_extent(const double depth = 1.0) const
	{
		const double s = zoom * depth;
		const double rx = std::max(pivot.x, 2.0 * half_window.x - pivot.x);   // farther edge from the pivot
		const double ry = std::max(pivot.y, 2.0 * half_window.y - pivot.y);
		return { (rx * std::abs(cos_r) + ry * std::abs(sin_r)) / s,
				 (rx * std::abs(sin_r) + ry * std::abs(cos_r)) / s };
	}
};