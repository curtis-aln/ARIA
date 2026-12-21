#pragma once

#include <SFML/Graphics.hpp>
#include <vector>

#include "plate_projection.h"
#include "../microscope/post_fx/post_fx.h"

// What the dish needs to know this frame
struct Dish
{
	sf::Vector2f world_center{};
	float        world_radius = 0.f;   // 0 = no dish
	sf::Vector2f camera_center{};
	float        zoom = 1.f;
	float        rotation_deg = 0.f;
	sf::Color    clear{};              // colour the flat world was cleared with
};

// Owns the off-screen flat world and shows it tilted, inside a glass dish. Render thread only.
class PlateView
{
	sf::RenderTexture flat_;
	sf::RenderTexture processed_;
	sf::Shader        composite_;
	std::vector<sf::Vertex> rim_;
	sf::Vector2u      flat_size_{};
	float             offset_y_ = 0.f;
	bool              ok_ = false;

	void draw_rim(sf::RenderWindow& window, const plate::Projection& p, sf::Vector2f center, float radius,
		sf::Color glass, float fade);

public:
	// Needs a live GL context.
	bool init();

	// The cleared off-screen target with the matching view set, or nullptr to draw to the window as usual.
	sf::RenderTexture* begin(sf::Vector2u window_size, const sf::View& camera_view, float zoom, float tilt_deg, sf::Color clear);

	// Target pixel where the camera centre lands. Valid after begin() has returned a target.
	[[nodiscard]] sf::Vector2f pivot() const
	{
		return { flat_size_.x * 0.5f, flat_size_.y * 0.5f - offset_y_ };
	}

	// Draws the target onto the window, tilted, with the dish.
	// True if the imaging mode was applied here, so PostFx must not apply it again.
	bool present(sf::RenderWindow& window, float tilt_deg, PostFx& post_fx, const ImagingStyle& style, const Dish& dish);
};

// Call from inside any tab's draw()
void draw_plate_ui();