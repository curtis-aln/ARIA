#pragma once

#include <SFML/System/Vector2.hpp>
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

	[[nodiscard]] static CameraFrame make(const sf::Vector2u window_size, const sf::Vector2f center, const float zoom, const float rotation_deg)
	{
		const double r = static_cast<double>(rotation_deg) * 3.14159265358979323846 / 180.0;
		return { { center.x, center.y },{ window_size.x * 0.5, window_size.y * 0.5 }, zoom, std::cos(r), std::sin(r) };
	}

	[[nodiscard]] bool is_upright() const { return std::abs(sin_r) < 1e-4 && cos_r > 0.0; }

	[[nodiscard]] sf::Vector2f to_screen(const double wx, const double wy, const double depth = 1.0) const
	{
		const double s = zoom * depth;
		const double dx = (wx - center.x) * s, dy = (wy - center.y) * s;
		return { static_cast<float>(cos_r * dx + sin_r * dy + half_window.x),
				 static_cast<float>(-sin_r * dx + cos_r * dy + half_window.y) };
	}

	// Half extents, in world units, of the axis-aligned world box that contains the whole screen at this depth
	[[nodiscard]] sf::Vector2<double> half_extent(const double depth = 1.0) const
	{
		const double s = zoom * depth;
		return { (half_window.x * std::abs(cos_r) + half_window.y * std::abs(sin_r)) / s,
				 (half_window.x * std::abs(sin_r) + half_window.y * std::abs(cos_r)) / s };
	}
};