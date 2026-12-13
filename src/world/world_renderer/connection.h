#pragma once

#include <SFML/System/Vector2.hpp>
#include <SFML/Graphics/Color.hpp>

struct Connection
{
	sf::Vector2f pos_a;
	sf::Vector2f pos_b;

	sf::Color col;

	float min_dist;
	float max_dist;

	float tension; // for colors
};