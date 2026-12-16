#pragma once

#include <SFML/Graphics.hpp>
#include <algorithm>
#include <cassert>
#include <cmath>
#include <vector>

#include "soft_body/soft_body_math.h"
#include "soft_body/soft_body_settings.h"
#include "soft_body/soft_body_types.h"

#include "cell_look/cell_look.h"

inline sf::Texture generateCircleTexture(float radius)
{
	if (radius == 0)
		return sf::Texture();

	const auto r = static_cast<unsigned>(radius * 2.f);
	sf::RenderTexture renderTexture({ r, r });
	sf::CircleShape circle(radius);
	circle.setFillColor(sf::Color::White);
	circle.setOrigin({ radius, radius });
	circle.setPosition({ radius, radius });
	renderTexture.clear(sf::Color::Transparent);
	renderTexture.draw(circle);
	renderTexture.display();

	sf::Texture tex = renderTexture.getTexture(); // copy BEFORE RenderTexture destructs
	return tex;
}


class CircleBatchRenderer
{
	// The absorb profile is exactly zero beyond this many radii, so its fan ring can be trimmed to it
	static constexpr float k_absorb_zero_radius = 0.97f;

	sf::RenderWindow* window_ = nullptr;

	// the texture is reused in the vertex array 
	sf::Texture texture;
	sf::VertexArray vertex_array{ sf::PrimitiveType::Triangles };

	// How far the sprite reaches past the circle radius, so halos fit in the quad, and how it is blended
	float quad_scale_ = 1.f;
	sf::BlendMode blend_ = sf::BlendAlpha;
	CellProfile profile_ = CellProfile::Body;

	size_t max_circles_ = 0;
	size_t circle_count_ = 0;

	std::vector<sf::Color> colors_{};
	std::vector<float> positions_x_{};
	std::vector<float> positions_y_{};
	std::vector<float> radii_{};

	// soft bodies: optional, owned by the caller, must stay alive until update() has run
	const std::vector<CellDeformation>* deformations_ = nullptr;
	bool apply_interior_shift_ = false;
	const ContactFans* contact_fans_ = nullptr;

public:
	explicit CircleBatchRenderer(sf::RenderWindow* window = nullptr, float circle_texture_radius = 0.f, size_t max_entities = 0)
	{
		init(window, circle_texture_radius, max_entities);
	}

	void init(sf::RenderWindow* window, float circle_texture_radius, size_t max_entities)
	{
		window_ = window;

		max_circles_ = max_entities;
		vertex_array.resize(max_entities * 6);   // optional: one-time allocation

		texture = generateCircleTexture(circle_texture_radius);
		texture.setSmooth(true);

		// removes shimmer when zoomed out
		texture.generateMipmap();
	}

	// One of the cell look passes: its own procedural texture, quad size and blend mode. Needs a live GL context.
	[[nodiscard]] bool init_profile(sf::RenderWindow* window, const CellProfile profile, const size_t max_entities)
	{
		profile_ = profile;
		window_ = window;
		max_circles_ = max_entities;
		vertex_array.resize(max_entities * 6);

		quad_scale_ = cell_profiles::extent(profile);
		blend_ = cell_profile_blend(profile);
		return build_cell_profile_texture(profile, texture);
	}

	// nullptr = plain quads. The interior shift moves the sprite against the membrane, so only the absorb and body
	// passes want it.
	void set_deformations(const std::vector<CellDeformation>* deformations, const bool apply_interior_shift)
	{
		deformations_ = deformations;
		apply_interior_shift_ = apply_interior_shift;
	}

	// nullptr = no squished cells
	void set_contact_fans(const ContactFans* fans) { contact_fans_ = fans; }

	// Fill this in place instead of set_colors() to skip a copy per frame. It must hold at least set_size() entries.
	std::vector<sf::Color>& color_buffer() { return colors_; }

	void set_colors(const std::vector<sf::Color>& colors) { colors_ = colors; }
	void set_positions(const std::vector<sf::Vector2f>& positions)
	{
		size_t size = positions.size();
		positions_x_.resize(size);
		positions_y_.resize(size);
		for (size_t i = 0; i < size; i += 1)
		{
			positions_x_[i] = positions[i].x;
			positions_y_[i] = positions[i].y;
		}
	}
	void set_radii(const std::vector<float>& radii) { radii_ = radii; }

	void set_size(const size_t size)
	{
		// max_circles_ == 0 means "unlimited" (the default-constructed value)
		circle_count_ = max_circles_ ? std::min(size, max_circles_) : size;
	}

	void update()
	{
		assert(circle_count_ <= positions_x_.size());
		assert(circle_count_ <= radii_.size());
		assert(circle_count_ <= colors_.size());

		const size_t count = std::min({ circle_count_, positions_x_.size(), radii_.size(), colors_.size() });
		const bool use_deformations = deformations_ && deformations_->size() >= count;
		const bool use_fans = contact_fans_ && contact_fans_->point_count.size() >= count
			&& contact_fans_->first_scale.size() >= count;

		vertex_array.resize(count_vertices(count, use_fans));

		size_t vertex_index = 0;
		for (size_t i = 0; i < count; ++i)
		{
			const CellDeformation deformation = use_deformations ? (*deformations_)[i] : CellDeformation{};
			const sf::Vector2f centre = {
				positions_x_[i] + (apply_interior_shift_ ? deformation.interior_shift_x : 0.f),
				positions_y_[i] + (apply_interior_shift_ ? deformation.interior_shift_y : 0.f) };

			if (use_fans && contact_fans_->point_count[i])
				emit_fan(vertex_index, i, centre, deformation);
			else
				emit_quad(vertex_index, i, centre, deformation);
		}
	}

	void render()
	{
		if (!window_ || vertex_array.getVertexCount() == 0) return;

		sf::RenderStates states;
		states.blendMode = blend_;
		states.texture = &texture;
		window_->draw(vertex_array, states);
	}

private:
	[[nodiscard]] size_t count_vertices(const size_t count, const bool use_fans) const
	{
		size_t total = count * 6;
		if (!use_fans)
			return total;
		for (size_t i = 0; i < count; ++i)
			if (const size_t points = contact_fans_->point_count[i])
				total += points * 3 - 6;   // a fan has 3 vertices per point, a quad 6
		return total;
	}

	[[nodiscard]] static sf::Vector2f deformed_point(const CellDeformation& d, const sf::Vector2f centre,
		const float offset_x, const float offset_y)
	{
		return { centre.x + d.xx * offset_x + d.xy * offset_y, centre.y + d.xy * offset_x + d.yy * offset_y };
	}

	// Pressed edges: more light for the additive passes, more absorption for the absorb pass.
	[[nodiscard]] sf::Color pressed_color(const sf::Color colour, const float edge_scale) const
	{
		const float gain = 1.f + SoftBodySettings::pressure_tint * std::max(0.f, 1.f - edge_scale);
		const auto to_byte = [](const float v) { return static_cast<std::uint8_t>(std::clamp(v + 0.5f, 0.f, 255.f)); };

		if (profile_ == CellProfile::Absorb)
			return { to_byte(static_cast<float>(colour.r) * gain), to_byte(static_cast<float>(colour.g) * gain),
				to_byte(static_cast<float>(colour.b) * gain), colour.a };
		return { colour.r, colour.g, colour.b, to_byte(static_cast<float>(colour.a) * gain) };
	}

	void emit_quad(size_t& vertex_index, const size_t i, const sf::Vector2f centre, const CellDeformation& d)
	{
		const float size = static_cast<float>(texture.getSize().x);
		const float half = radii_[i] * quad_scale_;
		const sf::Color colour = colors_[i];

		const sf::Vector2f top_left = deformed_point(d, centre, -half, -half);
		const sf::Vector2f top_right = deformed_point(d, centre, half, -half);
		const sf::Vector2f bottom_right = deformed_point(d, centre, half, half);
		const sf::Vector2f bottom_left = deformed_point(d, centre, -half, half);

		vertex_array[vertex_index + 0] = { .position = top_left,     .color = colour, .texCoords = { 0.f, 0.f } };
		vertex_array[vertex_index + 1] = { .position = top_right,    .color = colour, .texCoords = { size, 0.f } };
		vertex_array[vertex_index + 2] = { .position = bottom_right, .color = colour, .texCoords = { size, size } };
		vertex_array[vertex_index + 3] = { .position = top_left,     .color = colour, .texCoords = { 0.f, 0.f } };
		vertex_array[vertex_index + 4] = { .position = bottom_right, .color = colour, .texCoords = { size, size } };
		vertex_array[vertex_index + 5] = { .position = bottom_left,  .color = colour, .texCoords = { 0.f, size } };
		vertex_index += 6;
	}

	// Triangle fan around the centre; the texture is sampled along the same ring, so the sprite is clipped by the
	// ring instead of being a square.
	void emit_fan(size_t& vertex_index, const size_t i, const sf::Vector2f centre, const CellDeformation& d)
	{
		const int points = contact_fans_->point_count[i];
		const float half_texture = static_cast<float>(texture.getSize().x) * 0.5f;
		const sf::Color colour = colors_[i];

		// the ring's corner points sit at the sprite extent; the absorb ring is trimmed so its edge midpoints still
		// reach the zero of its profile
		const float ring_extent = profile_ == CellProfile::Absorb
			? k_absorb_zero_radius / std::cos(soft_body::k_pi / static_cast<float>(points))
			: quad_scale_;
		const float ring_radius = radii_[i] * ring_extent;
		const float texel_radius = half_texture * ring_extent / quad_scale_;

		const float* edge_scales = contact_fans_->edge_scales.data() + contact_fans_->first_scale[i];
		const auto& directions = soft_body::ring_directions(points);

		const auto ring_vertex = [&](const int k)
			{
				const sf::Vector2f dir = directions[static_cast<size_t>(k)];
				const float reach = ring_radius * edge_scales[k];
				return sf::Vertex{ .position = deformed_point(d, centre, dir.x * reach, dir.y * reach),
					.color = pressed_color(colour, edge_scales[k]),
					.texCoords = { half_texture + dir.x * texel_radius, half_texture + dir.y * texel_radius } };
			};

		for (int k = 0; k < points; ++k)
		{
			vertex_array[vertex_index++] = { .position = centre, .color = colour, .texCoords = { half_texture, half_texture } };
			vertex_array[vertex_index++] = ring_vertex(k);
			vertex_array[vertex_index++] = ring_vertex((k + 1) % points);
		}
	}
};