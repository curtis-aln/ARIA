#pragma once
#include <cstdint>
#include <vector>
#include <SFML/System/Vector2.hpp>

struct PheromoneImage
{
	std::vector<uint32_t> pixels;   // RGBA8, one per grid cell
	sf::Vector2u size{};
	sf::Vector2f cell_size{};
	uint64_t version = 0;           // 0 = nothing baked yet
};