#pragma once

#include <SFML/Graphics.hpp>
#include <algorithm>
#include <cassert>
#include <vector>

#include "soft_body//soft_body_settings.h"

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
	sf::RenderWindow* window_ = nullptr;

	// the texture is reused in the vertex array 
	sf::Texture texture;
	sf::VertexArray vertex_array{ sf::PrimitiveType::Triangles };

	// How far the sprite reaches past the circle radius, so halos fit in the quad, and how it is blended
	float quad_scale_ = 1.f;
	sf::BlendMode blend_ = sf::BlendAlpha;

	size_t max_circles_ = 0;
	size_t circle_count_ = 0;
	float tex_size = 0.f;

	// keeping pointers to the data vectors to avoid passing them every frame
	std::vector<sf::Color> colors_{};
	std::vector<float> positions_x_{};
	std::vector<float> positions_y_{};
	std::vector<float> radii_{};

	const std::vector<SoftDeform>* deform_ = nullptr;
	bool use_offset_ = false;

	CellProfile profile_ = CellProfile::Body;
	const SoftRings* rings_ = nullptr;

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

	void set_deform(const std::vector<SoftDeform>* deform, const bool use_offset = false)
	{
		deform_ = deform;
		use_offset_ = use_offset;
	}

	void set_rings(const SoftRings* rings) { rings_ = rings; }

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

		const size_t n = std::min({ circle_count_, positions_x_.size(), radii_.size(), colors_.size() });

		const bool soft = deform_ && deform_->size() >= n;
		const bool rings = rings_ && rings_->n.size() >= n && rings_->off.size() >= n;

		size_t total = n * 6;
		if (rings)
			for (size_t i = 0; i < n; ++i)
				if (rings_->n[i])
					total += static_cast<size_t>(rings_->n[i]) * 3 - 6;
		vertex_array.resize(total);

		tex_size = static_cast<float>(texture.getSize().x);
		const float half_tex = tex_size * 0.5f;
		const float u0 = 0.f, v0 = 0.f;
		const float u1 = tex_size, v1 = tex_size;

		// pressed edges: more light for the additive passes, more absorption for the absorb pass
		const auto tint = [this](const sf::Color c, const float f)
			{
				const float k = 1.f + SoftBodySettings::pressure * std::max(0.f, 1.f - f);
				const auto b = [](const float v) { return static_cast<std::uint8_t>(std::clamp(v + 0.5f, 0.f, 255.f)); };
				if (profile_ == CellProfile::Absorb)
					return sf::Color(b(c.r * k), b(c.g * k), b(c.b * k), c.a);
				return sf::Color(c.r, c.g, c.b, b(static_cast<float>(c.a) * k));
			};

		size_t vi = 0;
		for (size_t i = 0; i < n; ++i)
		{
			const SoftDeform d = soft ? (*deform_)[i] : SoftDeform{};
			const float pos_x = positions_x_[i] + (use_offset_ ? d.ox : 0.f);
			const float pos_y = positions_y_[i] + (use_offset_ ? d.oy : 0.f);

			const float r = radii_[i] * quad_scale_;
			const sf::Color col = colors_[i];

			const auto off = [&](const float ox, const float oy)
				{
					return sf::Vector2f{ pos_x + d.xx * ox + d.xy * oy, pos_y + d.xy * ox + d.yy * oy };
				};

			if (rings && rings_->n[i])
			{
				const int N = rings_->n[i];
				const float ring_ext = profile_ == CellProfile::Absorb ? 0.97f / std::cos(3.14159265f / static_cast<float>(N)) : quad_scale_;
				const float rad = radii_[i] * ring_ext;
				const float tc = half_tex * ring_ext / quad_scale_;
				const float* f = rings_->f.data() + rings_->off[i];
				const auto& dirs = soft_ring_dirs(N);

				const auto ring_vertex = [&](const int q)
					{
						const sf::Vector2f u = dirs[static_cast<size_t>(q)];
						const float s = rad * f[q];
						return sf::Vertex{ .position = off(u.x * s, u.y * s), .color = tint(col, f[q]),
							.texCoords = { half_tex + u.x * tc, half_tex + u.y * tc } };
					};

				for (int k = 0; k < N; ++k)
				{
					vertex_array[vi++] = { .position = { pos_x, pos_y }, .color = col, .texCoords = { half_tex, half_tex } };
					vertex_array[vi++] = ring_vertex(k);
					vertex_array[vi++] = ring_vertex((k + 1) % N);
				}
				continue;
			}

			const sf::Vector2f p00 = off(-r, -r), p10 = off(r, -r), p11 = off(r, r), p01 = off(-r, r);
			vertex_array[vi + 0] = { .position = p00, .color = col, .texCoords = { u0, v0 } };
			vertex_array[vi + 1] = { .position = p10, .color = col, .texCoords = { u1, v0 } };
			vertex_array[vi + 2] = { .position = p11, .color = col, .texCoords = { u1, v1 } };
			vertex_array[vi + 3] = { .position = p00, .color = col, .texCoords = { u0, v0 } };
			vertex_array[vi + 4] = { .position = p11, .color = col, .texCoords = { u1, v1 } };
			vertex_array[vi + 5] = { .position = p01, .color = col, .texCoords = { u0, v1 } };
			vi += 6;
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
};