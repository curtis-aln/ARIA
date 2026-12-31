#pragma once
#include <SFML/System/Vector2.hpp>
#include <cstddef>
#include <memory>
#include <string>


namespace sf { class RenderTarget; }
struct SpatialGridData;

class SpatialGridRenderer
{
public:
	SpatialGridRenderer();
	~SpatialGridRenderer();
	SpatialGridRenderer(const SpatialGridRenderer&) = delete;
	SpatialGridRenderer& operator=(const SpatialGridRenderer&) = delete;

	void render(sf::RenderTarget& target, const SpatialGridData& grid,
		sf::Vector2f query_pos, float query_radius = 0.f);

private:
	struct Gfx;
	std::unique_ptr<Gfx> m_gfx;
	sf::Vector2f m_cell_dim{};
	std::size_t m_cells_x = 0, m_cells_y = 0;
	void build_line_buffer(const SpatialGridData& grid);
	void load_font();
	static std::string fmt_float(float v);
};