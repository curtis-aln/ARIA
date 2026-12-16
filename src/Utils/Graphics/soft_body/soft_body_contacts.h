#pragma once

#include <cstdint>
#include <vector>

#include <SFML/System/Vector2.hpp>

#include "soft_body_types.h"

namespace soft_body
{
	// Contact squish: finds touching large cells with a uniform grid built from the snapshot positions (not the
	// sim's grids) and turns each contact into a flattened face on a fan ring. Render thread only.
	class ContactFanBuilder
	{
	public:
		void build(const std::vector<sf::Vector2f>& positions, const std::vector<float>& radii,
			float zoom, ContactFans& fans);

	private:
		void collect_candidates(const std::vector<sf::Vector2f>& positions, const std::vector<float>& radii,
			float zoom, size_t max_count);
		void build_grid(const std::vector<sf::Vector2f>& positions);

		// candidates, grid and their scratch buffers are members so nothing allocates per frame
		std::vector<uint32_t> m_candidates_{};      // render indices of cells large enough to squish
		std::vector<uint32_t> m_grid_cell_of_{};    // grid cell of each candidate
		std::vector<uint32_t> m_grid_start_{};
		std::vector<uint32_t> m_grid_fill_{};
		std::vector<uint32_t> m_grid_items_{};

		sf::Vector2f m_bounds_min_{};
		sf::Vector2f m_bounds_max_{};
		float m_max_radius_ = 0.f;
		float m_grid_cell_size_ = 1.f;
		int m_grid_width_ = 1;
		int m_grid_height_ = 1;

	};
}