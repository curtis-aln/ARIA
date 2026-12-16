#include "soft_body_contacts.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>

#include "soft_body_math.h"

namespace soft_body
{
	namespace
	{
		constexpr int k_max_contacts = 4;
		constexpr float k_min_quality = 0.05f;
		constexpr float k_min_overlap = 1e-4f;
		constexpr float k_max_grid_cells_per_axis = 128.f;
		constexpr float k_min_edge_scale = 0.3f;
		constexpr float k_max_edge_scale = 1.5f;

		struct Contact
		{
			float normal_x, normal_y;   // unit vector from this cell towards the other
			float overlap;              // how deep the circles overlap (after skin and fade)
			float face_distance;        // centre to the flat face
			float flatten;              // how much this cell gives way
		};

		// Keeps the k_max_contacts deepest contacts.
		class ContactSet
		{
		public:
			void insert(const Contact& contact)
			{
				if (m_count_ < k_max_contacts)
				{
					m_items_[static_cast<size_t>(m_count_++)] = contact;
					return;
				}
				size_t weakest = 0;
				for (size_t k = 1; k < k_max_contacts; ++k)
					if (m_items_[k].overlap < m_items_[weakest].overlap)
						weakest = k;
				if (contact.overlap > m_items_[weakest].overlap)
					m_items_[weakest] = contact;
			}

			[[nodiscard]] int size() const { return m_count_; }
			[[nodiscard]] const Contact& operator[](const int k) const { return m_items_[static_cast<size_t>(k)]; }

		private:
			std::array<Contact, k_max_contacts> m_items_{};
			int m_count_ = 0;
		};

		[[nodiscard]] int ring_point_count(const float radius_px, const float quality)
		{
			if (radius_px < 30.f || quality < 0.5f)
				return 12;
			return radius_px < 60.f ? 16 : 24;
		}

		// How far the ring point in direction `dir` is pulled in by flat faces, and pushed out by the side bulge.
		[[nodiscard]] float edge_scale(const ContactSet& contacts, const sf::Vector2f dir, const float radius)
		{
			using S = SoftBodySettings;
			float scale = 1.f;
			for (int k = 0; k < contacts.size(); ++k)
			{
				const float cosine = dir.x * contacts[k].normal_x + dir.y * contacts[k].normal_y;
				scale += S::side_bulge * (contacts[k].flatten / radius) * (1.f - cosine * cosine);
			}
			for (int k = 0; k < contacts.size(); ++k)
			{
				const float cosine = dir.x * contacts[k].normal_x + dir.y * contacts[k].normal_y;
				if (cosine > 1e-3f)
					scale = smooth_min(scale, contacts[k].face_distance / (radius * cosine), S::corner_smoothing);
			}
			return std::clamp(scale, k_min_edge_scale, k_max_edge_scale);
		}
	}

	void ContactFanBuilder::collect_candidates(const std::vector<sf::Vector2f>& positions,
		const std::vector<float>& radii, const float zoom, const size_t max_count)
	{
		const size_t cell_count = std::min(positions.size(), radii.size());
		const float inf = std::numeric_limits<float>::max();

		m_candidates_.clear();
		m_max_radius_ = 0.f;
		m_bounds_min_ = { inf, inf };
		m_bounds_max_ = { -inf, -inf };

		for (size_t i = 0; i < cell_count; ++i)
		{
			if (radii[i] * zoom < SoftBodySettings::contact_min_px)
				continue;
			m_candidates_.push_back(static_cast<uint32_t>(i));
			m_max_radius_ = std::max(m_max_radius_, radii[i]);
			m_bounds_min_ = { std::min(m_bounds_min_.x, positions[i].x), std::min(m_bounds_min_.y, positions[i].y) };
			m_bounds_max_ = { std::max(m_bounds_max_.x, positions[i].x), std::max(m_bounds_max_.y, positions[i].y) };
		}

		if (m_candidates_.size() > max_count)
			m_candidates_.resize(max_count);
	}

	void ContactFanBuilder::build_grid(const std::vector<sf::Vector2f>& positions)
	{
		const float width = m_bounds_max_.x - m_bounds_min_.x;
		const float height = m_bounds_max_.y - m_bounds_min_.y;
		m_grid_cell_size_ = std::max({ 2.f * m_max_radius_ * (1.f + std::max(SoftBodySettings::contact_skin, 0.f)),
			width / k_max_grid_cells_per_axis, height / k_max_grid_cells_per_axis, 1e-3f });
		m_grid_width_ = static_cast<int>(width / m_grid_cell_size_) + 1;
		m_grid_height_ = static_cast<int>(height / m_grid_cell_size_) + 1;

		// counting sort of the candidates into grid cells
		m_grid_cell_of_.resize(m_candidates_.size());
		m_grid_start_.assign(static_cast<size_t>(m_grid_width_) * static_cast<size_t>(m_grid_height_) + 1, 0);
		for (size_t c = 0; c < m_candidates_.size(); ++c)
		{
			const sf::Vector2f p = positions[m_candidates_[c]];
			const int gx = std::clamp(static_cast<int>((p.x - m_bounds_min_.x) / m_grid_cell_size_), 0, m_grid_width_ - 1);
			const int gy = std::clamp(static_cast<int>((p.y - m_bounds_min_.y) / m_grid_cell_size_), 0, m_grid_height_ - 1);
			m_grid_cell_of_[c] = static_cast<uint32_t>(gy * m_grid_width_ + gx);
			++m_grid_start_[m_grid_cell_of_[c] + 1];
		}
		for (size_t k = 1; k < m_grid_start_.size(); ++k)
			m_grid_start_[k] += m_grid_start_[k - 1];

		m_grid_fill_ = m_grid_start_;
		m_grid_items_.resize(m_candidates_.size());
		for (size_t c = 0; c < m_candidates_.size(); ++c)
			m_grid_items_[m_grid_fill_[m_grid_cell_of_[c]]++] = m_candidates_[c];
	}

	void ContactFanBuilder::build(const std::vector<sf::Vector2f>& positions, const std::vector<float>& radii,
		const float zoom, ContactFans& fans)
	{
		using S = SoftBodySettings;
		fans.clear();
		SoftBodyStats::squished_cells = 0;
		if (!S::contact_squish_enabled || S::max_flatten <= 0.f)
			return;

		const float quality = S::budget_governor_enabled ? S::quality : 1.f;
		if (quality < k_min_quality)
			return;

		const size_t max_count = static_cast<size_t>(std::max(static_cast<float>(S::max_squished_cells) * quality, 0.f));
		collect_candidates(positions, radii, zoom, max_count);
		if (m_candidates_.size() < 2)
			return;
		build_grid(positions);

		const size_t cell_count = std::min(positions.size(), radii.size());
		fans.point_count.assign(cell_count, 0);
		fans.first_scale.resize(cell_count);

		size_t squished = 0;
		for (size_t c = 0; c < m_candidates_.size(); ++c)
		{
			const uint32_t i = m_candidates_[c];
			const float radius = radii[i];
			const float radius_px = radius * zoom;
			const float fade = smoothstep(S::contact_min_px, S::contact_min_px * 1.5f, radius_px);

			// contacts with the 3x3 neighbourhood of this cell's grid cell
			ContactSet contacts;
			const int centre_x = static_cast<int>(m_grid_cell_of_[c]) % m_grid_width_;
			const int centre_y = static_cast<int>(m_grid_cell_of_[c]) / m_grid_width_;
			for (int gy = std::max(centre_y - 1, 0); gy <= std::min(centre_y + 1, m_grid_height_ - 1); ++gy)
				for (int gx = std::max(centre_x - 1, 0); gx <= std::min(centre_x + 1, m_grid_width_ - 1); ++gx)
				{
					const size_t g = static_cast<size_t>(gy * m_grid_width_ + gx);
					for (uint32_t t = m_grid_start_[g]; t < m_grid_start_[g + 1]; ++t)
					{
						const uint32_t j = m_grid_items_[t];
						if (j == i)
							continue;
						const float dx = positions[j].x - positions[i].x;
						const float dy = positions[j].y - positions[i].y;
						const float distance = std::hypot(dx, dy);
						if (distance < 1e-4f)
							continue;

						const float radii_sum = radius + radii[j];
						const float overlap = (radii_sum - distance + S::contact_skin * radii_sum) * fade;
						if (overlap <= k_min_overlap)
							continue;

						// the smaller cell gives way more
						const float flatten = std::min(radii[j] / radii_sum * overlap, S::max_flatten * radius);
						contacts.insert({ dx / distance, dy / distance, overlap, radius - flatten, flatten });
					}
				}
			if (contacts.size() == 0)
				continue;

			const int points = ring_point_count(radius_px, quality);
			const auto& directions = ring_directions(points);
			fans.point_count[i] = static_cast<uint8_t>(points);
			fans.first_scale[i] = static_cast<uint32_t>(fans.edge_scales.size());
			for (const sf::Vector2f direction : directions)
				fans.edge_scales.push_back(edge_scale(contacts, direction, radius));
			++squished;
		}

		SoftBodyStats::squished_cells = squished;
		fans.any = squished > 0;
	}
}