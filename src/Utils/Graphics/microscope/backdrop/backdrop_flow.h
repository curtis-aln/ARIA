#pragma once

#include <cmath>

#include <SFML/System/Vector2.hpp>

#include "backdrop_layers.h"

namespace backdrop
{
	// Direction of a layer's current, in radians. shear = 0 gives the one shared current of the original look;
	// above 0 every layer turns away from it by its own amount so neighbouring layers slide past each other.
	[[nodiscard]] inline double drift_angle(const int index, const double t, const float shear)
	{
		const double shared = 0.6 + 0.9 * std::sin(t * 0.017) + 0.35 * std::sin(t * 0.05 + 2.0 * index);
		return shared + static_cast<double>(shear) * 1.2 * std::sin(index * 1.7 + 0.5);
	}

	// Screen pixels per second.
	[[nodiscard]] inline sf::Vector2<double> drift_px_per_s(const BackdropLayer& layer, const int index, const double t, const float shear)
	{
		const double angle = drift_angle(index, t, shear);
		const double speed = layer.drift_px * (1.0 + 0.4 * static_cast<double>(shear) * std::sin(index * 2.3 + 1.0));
		return { std::cos(angle) * speed, std::sin(angle) * speed };
	}
}