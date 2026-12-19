#pragma once

#include <SFML/Graphics.hpp>
#include <algorithm>
#include <cassert>
#include <cmath>
#include <vector>
#include <array> 
#include <cstdint>

#include "soft_body/soft_body_math.h"
#include "soft_body/soft_body_settings.h"
#include "soft_body/soft_body_types.h"

#include "cell_look/cell_look.h"

class CircleBatchRenderer
{
	// The absorb profile is exactly zero beyond this many radii, so its fan ring can be trimmed to it
	cell_profiles::Species species_ = cell_profiles::Species::Cell;
	size_t first_ = 0;                             // this batch draws [first_, first_ + circle_count_) of the render arrays
	const std::vector<uint32_t>* ids_ = nullptr;   // optional: spins each sprite's texture by its id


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


	// One of the cell look passes: its own procedural texture, quad size and blend mode. Needs a live GL context.
	[[nodiscard]] bool init_profile(sf::RenderWindow* window, const CellSpecies species, const CellProfile profile, const size_t max_entities)
	{
		species_ = species;
		profile_ = profile;
		window_ = window;
		max_circles_ = max_entities;
		vertex_array.resize(max_entities * 6);

		quad_scale_ = cell_profiles::extent(profile, species);
		blend_ = cell_profile_blend(profile);
		return build_cell_profile_texture(profile, texture, species);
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

	
	// The slice of the render arrays this batch draws. Call before set_positions / set_radii.
	void set_slice(const size_t first, const size_t count)
	{
		first_ = first;
		circle_count_ = max_circles_ ? std::min(count, max_circles_) : count;
	}

	void set_ids(const std::vector<uint32_t>* ids) { ids_ = ids; }

	void set_positions(const std::vector<sf::Vector2f>& positions)
	{
		const size_t n = available(positions.size());
		positions_x_.resize(n);
		positions_y_.resize(n);
		for (size_t i = 0; i < n; ++i)
		{
			positions_x_[i] = positions[first_ + i].x;
			positions_y_[i] = positions[first_ + i].y;
		}
	}

	void set_radii(const std::vector<float>& radii)
	{
		const size_t n = available(radii.size());
		radii_.resize(n);
		if (n)
			std::copy_n(radii.begin() + first_, n, radii_.begin());
	}

	void update()
	{
		assert(circle_count_ <= positions_x_.size());
		assert(circle_count_ <= radii_.size());
		assert(circle_count_ <= colors_.size());

		const size_t count = std::min({ circle_count_, positions_x_.size(), radii_.size(), colors_.size() });
		const bool use_deformations = deformations_ && deformations_->size() >= first_ + count;
		const bool use_fans = contact_fans_ && contact_fans_->point_count.size() >= first_ + count
			&& contact_fans_->first_scale.size() >= first_ + count;

		vertex_array.resize(count_vertices(count, use_fans));

		size_t vertex_index = 0;
		for (size_t i = 0; i < count; ++i)
		{
			const size_t g = first_ + i;   // index into the arrays every batch shares; i indexes this batch's own buffers
			const CellDeformation deformation = use_deformations ? (*deformations_)[g] : CellDeformation{};
			const sf::Vector2f centre = {
				positions_x_[i] + (apply_interior_shift_ ? deformation.interior_shift_x : 0.f),
				positions_y_[i] + (apply_interior_shift_ ? deformation.interior_shift_y : 0.f) };

			if (use_fans && contact_fans_->point_count[g])
				emit_fan(vertex_index, i, g, centre, deformation);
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

	[[nodiscard]] size_t available(const size_t size) const { return size > first_ ? std::min(circle_count_, size - first_) : 0; }

	// A fixed spin per entity, derived from its id, applied to the texture coordinates only
	[[nodiscard]] sf::Vector2f rotation(const size_t i) const
	{
		if (!ids_ || first_ + i >= ids_->size())
			return { 1.f, 0.f };

		static const std::array<sf::Vector2f, 256> table = [] {
			std::array<sf::Vector2f, 256> t{};
			for (size_t k = 0; k < t.size(); ++k)
			{
				const float a = 2.f * soft_body::k_pi * static_cast<float>(k) / 256.f;
				t[k] = { std::cos(a), std::sin(a) };
			}
			return t;
			}();
		return table[((*ids_)[first_ + i] * 2654435761u) >> 24];
	}

	[[nodiscard]] size_t count_vertices(const size_t count, const bool use_fans) const
	{
		size_t total = count * 6;
		if (!use_fans)
			return total;
		for (size_t i = 0; i < count; ++i)
			if (const size_t points = contact_fans_->point_count[first_ + i])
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
		const float mid = size * 0.5f;
		const float half = radii_[i] * quad_scale_;
		const sf::Color colour = colors_[i];
		const sf::Vector2f rot = rotation(i);

		const auto tex = [&](const float sx, const float sy)
			{
				const float x = sx * mid, y = sy * mid;
				return sf::Vector2f{ mid + rot.x * x - rot.y * y, mid + rot.y * x + rot.x * y };
			};

		const sf::Vector2f top_left = deformed_point(d, centre, -half, -half);
		const sf::Vector2f top_right = deformed_point(d, centre, half, -half);
		const sf::Vector2f bottom_right = deformed_point(d, centre, half, half);
		const sf::Vector2f bottom_left = deformed_point(d, centre, -half, half);

		vertex_array[vertex_index + 0] = { .position = top_left,     .color = colour, .texCoords = tex(-1.f, -1.f) };
		vertex_array[vertex_index + 1] = { .position = top_right,    .color = colour, .texCoords = tex(1.f, -1.f) };
		vertex_array[vertex_index + 2] = { .position = bottom_right, .color = colour, .texCoords = tex(1.f, 1.f) };
		vertex_array[vertex_index + 3] = { .position = top_left,     .color = colour, .texCoords = tex(-1.f, -1.f) };
		vertex_array[vertex_index + 4] = { .position = bottom_right, .color = colour, .texCoords = tex(1.f, 1.f) };
		vertex_array[vertex_index + 5] = { .position = bottom_left,  .color = colour, .texCoords = tex(-1.f, 1.f) };
		vertex_index += 6;
	}

	// Triangle fan around the centre; the texture is sampled along the same ring, so the sprite is clipped by the
	// ring instead of being a square.
	void emit_fan(size_t& vertex_index, const size_t i, const size_t g, const sf::Vector2f centre, const CellDeformation& d)
	{
		const int points = contact_fans_->point_count[g];
		const float half_texture = static_cast<float>(texture.getSize().x) * 0.5f;
		const sf::Color colour = colors_[i];
		const sf::Vector2f rot = rotation(i);

		const float ring_extent = profile_ == CellProfile::Absorb
			? cell_profiles::absorb_zero_radius(species_) / std::cos(soft_body::k_pi / static_cast<float>(points))
			: quad_scale_;
		const float ring_radius = radii_[i] * ring_extent;
		const float texel_radius = half_texture * ring_extent / quad_scale_;

		const float* edge_scales = contact_fans_->edge_scales.data() + contact_fans_->first_scale[g];
		const auto& directions = soft_body::ring_directions(points);

		const auto ring_vertex = [&](const int k)
			{
				const sf::Vector2f dir = directions[static_cast<size_t>(k)];
				const float reach = ring_radius * edge_scales[k];
				const float tx = (rot.x * dir.x - rot.y * dir.y) * texel_radius;
				const float ty = (rot.y * dir.x + rot.x * dir.y) * texel_radius;
				return sf::Vertex{ .position = deformed_point(d, centre, dir.x * reach, dir.y * reach),
					.color = pressed_color(colour, edge_scales[k]),
					.texCoords = { half_texture + tx, half_texture + ty } };
			};

		for (int k = 0; k < points; ++k)
		{
			vertex_array[vertex_index++] = { .position = centre, .color = colour, .texCoords = { half_texture, half_texture } };
			vertex_array[vertex_index++] = ring_vertex(k);
			vertex_array[vertex_index++] = ring_vertex((k + 1) % points);
		}
	}
};