#pragma once

#include <SFML/Graphics.hpp>
#include <algorithm>
#include <cassert>
#include <vector>

#include "../cell_look/cell_look.h"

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
		// catch the caller bug in debug...
		assert(circle_count_ <= positions_x_.size());
		assert(circle_count_ <= radii_.size());
		assert(circle_count_ <= colors_.size());

		// ...and never read out of bounds in release
		const size_t n = std::min({ circle_count_, positions_x_.size(), radii_.size(), colors_.size() });

		vertex_array.resize(n * 6);
		tex_size = static_cast<float>(texture.getSize().x);
		const float u0 = 0.f, v0 = 0.f;
		const float u1 = tex_size, v1 = tex_size;

		for (size_t i = 0; i < n; ++i)
		{
			const size_t base = i * 6;
			const float pos_x = (positions_x_)[i];
			const float pos_y = (positions_y_)[i];
			const float r = (radii_)[i] * quad_scale_;
			const sf::Color col = (colors_)[i];

			vertex_array[base + 0] = { .position = { pos_x - r, pos_y - r }, .color = col, .texCoords = { u0, v0 } };
			vertex_array[base + 1] = { .position = { pos_x + r, pos_y - r }, .color = col, .texCoords = { u1, v0 } };
			vertex_array[base + 2] = { .position = { pos_x + r, pos_y + r }, .color = col, .texCoords = { u1, v1 } };
			vertex_array[base + 3] = { .position = { pos_x - r, pos_y - r }, .color = col, .texCoords = { u0, v0 } };
			vertex_array[base + 4] = { .position = { pos_x + r, pos_y + r }, .color = col, .texCoords = { u1, v1 } };
			vertex_array[base + 5] = { .position = { pos_x - r, pos_y + r }, .color = col, .texCoords = { u0, v1 } };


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