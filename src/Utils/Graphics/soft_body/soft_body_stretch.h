#pragma once

#include <vector>

#include <SFML/System/Vector2.hpp>

#include "soft_body_types.h"

namespace soft_body
{
	// Stateless squash and stretch along the velocity. Fills deformations[i] for every cell (identity where
	// nothing happens). Returns false if no cell is stretched.
	bool build_speed_stretch(const std::vector<sf::Vector2f>& velocities, const std::vector<float>& radii,
		float zoom, std::vector<CellDeformation>& deformations);
}