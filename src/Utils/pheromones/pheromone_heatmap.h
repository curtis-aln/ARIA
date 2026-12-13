// pheromone_heatmap.h
#pragma once
#include <cstdint>
#include <SFML/Graphics/Sprite.hpp>
#include <SFML/Graphics/Texture.hpp>
#include "pheromone_image.h"

class PheromoneHeatmap
{
public:
	PheromoneHeatmap() = default;
	PheromoneHeatmap(const PheromoneHeatmap&) = delete;
	PheromoneHeatmap& operator=(const PheromoneHeatmap&) = delete;

	void update(const PheromoneImage& img);   // uploads only if img is newer than the last upload
	const sf::Sprite& sprite() const { return m_sprite; }
	bool has_image() const { return m_version != 0; }

private:
	sf::Texture m_texture;
	sf::Sprite m_sprite{ m_texture };
	uint64_t m_version = 0;
};