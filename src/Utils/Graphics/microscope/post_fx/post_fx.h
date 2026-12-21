#pragma once

#include <SFML/Graphics.hpp>
#include <cstdint>

#include "../imaging/imaging_settings.h"   // ImagingStyle (needed for the default argument in apply)

class PostFx
{
	sf::Shader         dof_shader_;
	sf::Shader         vig_shader_;
	sf::Texture        frame_;
	sf::RectangleShape vig_quad_;
	sf::Vector2u       last_size_{};
	std::uint64_t      frame_count_ = 0;   // drives the grain, so it re-rolls every frame even if time is paused
	bool               ok_ = false;

	sf::Shader img_shader_;
	bool       img_ok_ = false;

	// Everything that only depends on the window size.
	void on_size_changed(sf::Vector2u size);

	static void upload_imaging(sf::Shader& sh, const ImagingStyle& st, sf::Vector2u size);

public:
	// Needs a live GL context (create the window first).
	bool init();

	// Imaging only, src into dst (same size). False if nothing was drawn.
	bool apply_imaging(const sf::Texture& src, sf::RenderTarget& dst, const ImagingStyle& style, sf::Vector2u window_size);

	// Call after the world is drawn, before ImGui renders and before display().
	// time_s is any steadily increasing clock in seconds; it only drives the slow lighting drift.
	void apply(sf::RenderWindow& win, float zoom, float time_s = 0.f, float world_defocus = 0.f,
		const ImagingStyle& style = ImagingStyle{});
};