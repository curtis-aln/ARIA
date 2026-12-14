#pragma once

#include <SFML/Graphics/Color.hpp>
#include <array>

namespace backdrop
{
	struct Hsv { float h, s, v; };   // h in degrees, s and v in 0..1

	struct Palette
	{
		std::array<sf::Color, 3> tint; // cool, analogous, warm
		sf::Color                fog;  // the preset's own hue at full brightness
	};

	Hsv       to_hsv(sf::Color c);
	sf::Color from_hsv(float h, float s, float v);
	sf::Color lerp_color(sf::Color a, sf::Color b, float t);

	// Pale, low saturation tints so nothing competes with the saturated food and cells. The hue follows
	// the active background preset and wanders a few degrees over minutes ("tide").
	Palette make_palette(double t);

	std::array<sf::Color, 3> make_tints(const Palette& p, float fog);
}