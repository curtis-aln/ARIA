// pheromone_heatmap.cpp
#include "pheromone_heatmap.h"
#include <stdexcept>

void PheromoneHeatmap::update(const PheromoneImage& img)
{
	// '>' not '!=': the three snapshot slots hold images from different ticks, so the newest
	// published slot can carry an older image. Never go backwards.
	if (img.version <= m_version)
		return;
	if (img.pixels.size() != static_cast<size_t>(img.size.x) * img.size.y)
		return;

	if (m_texture.getSize() != img.size)
	{
		if (!m_texture.resize(img.size))
			throw std::runtime_error("Failed to resize pheromone heatmap texture.");
		m_texture.setSmooth(true);
		m_sprite.setTexture(m_texture, true);
	}

	m_texture.update(reinterpret_cast<const uint8_t*>(img.pixels.data()));
	m_sprite.setScale(img.cell_size);
	m_sprite.setPosition({ 0.f, 0.f });
	m_version = img.version;
}