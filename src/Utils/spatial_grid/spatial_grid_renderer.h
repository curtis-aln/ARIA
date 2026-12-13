#pragma once
#include <SFML/System/Vector2.hpp>
#include <cstddef>
#include <memory>
#include <string>


namespace sf { class RenderWindow; }
struct SimpleSpatialGrid;

class SpatialGridRenderer
{
public:
	explicit SpatialGridRenderer(const SimpleSpatialGrid* grid);
	~SpatialGridRenderer();
	SpatialGridRenderer(const SpatialGridRenderer&) = delete;
	SpatialGridRenderer& operator=(const SpatialGridRenderer&) = delete;

	void rebuild();
	void render(sf::RenderWindow& window, sf::Vector2f query_pos, float query_radius = 0.f) const;

private:
	struct Gfx;
	const SimpleSpatialGrid* m_grid;
	std::unique_ptr<Gfx> m_gfx;
	sf::Vector2f m_cell_dim{};
	std::size_t m_cells_x = 0, m_cells_y = 0;
	void sync_dimensions();
	void build_line_buffer();
	void load_font();
	static std::string fmt_float(float v);
};