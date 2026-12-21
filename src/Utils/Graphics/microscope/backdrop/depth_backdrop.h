#pragma once

#include <SFML/Graphics/BlendMode.hpp>
#include <SFML/Graphics/Texture.hpp>
#include <SFML/Graphics/Vertex.hpp>
#include <SFML/Graphics/View.hpp>
#include <SFML/System/Vector2.hpp>
#include <array>
#include <vector>

#include "backdrop_layers.h"   // k_backdrop_total_layers
#include "../imaging/image_mode.h"

namespace sf { class RenderTarget; }

/*
Parallax depth backdrop. Render thread only.

Each layer is an infinite, procedurally generated field of soft sprites. Nothing is stored per world
position: the visible tiles are re-derived from a hash every frame, so the cost depends on the window
size and the layer count, never on the world size.

A layer with depth f appears at screen = (P - camera) * zoom * f + window / 2, so it pans at f times the
world speed and zooms about the screen centre without sliding. Two neighbouring octaves of tile size are
cross-faded as zoom changes, which keeps the on-screen density steady from 0.001x to 1000x.

Besides the glowing sprites there are dark ones that block light (drawn before the world), and effects of
the instrument fixed to the screen: lens dust (drawn with the front sprites) and a vignette (multiplied
over everything, before post fx).
*/
class DepthBackdrop
{
	sf::Texture             m_atlas_{};
	std::vector<sf::Vertex> m_back_{};       // glowing sprites behind the world
	std::vector<sf::Vertex> m_dark_{};       // light blockers behind the world
	std::vector<sf::Vertex> m_front_{};      // glowing sprites in front of the world
	std::vector<sf::Vertex> m_lens_{};       // lens dust, fixed to the screen
	std::vector<sf::Vertex> m_vignette_{};   // multiplied over everything
	sf::View                m_pixel_view_{};    // pixels of the target holding the world
	sf::View                m_window_view_{};   // pixels of the window

	// per-layer drift, accumulated in layer units so zooming never makes a layer jump
	std::array<sf::Vector2<double>, k_backdrop_total_layers> m_offsets_{};
	double m_time_ = 0.0;
	bool   m_ready_ = false;

public:
	// Needs a live GL context (create the window first). False means the backdrop stays off.
	bool init();

	// Rebuilds the vertex lists for this frame. Cheap when disabled.
	// focus_depth is the depth the lens is focused at (see LensFocus::update): 1 = the world plane, so the
	// default leaves the backdrop looking exactly as designed.
	// target_size and pivot describe what the particles are drawn into: the window, or the flat texture in plate view.
	void update(sf::Vector2u window_size, sf::Vector2u target_size, sf::Vector2f pivot, sf::Vector2f camera_center, float zoom, float dt, float focus_depth = 1.f,
		const ImagingStyle& style = ImagingStyle{}, float rotation_degrees = 0.f);

	void draw_back(sf::RenderTarget& target) const;  // before the world
	void draw_front(sf::RenderTarget& target) const; // after the world, same target
	void draw_lens(sf::RenderTarget& target) const;  // dust and vignette, on the window, before post fx

private:
	// texture == nullptr draws untextured vertices
	void draw_batch(sf::RenderTarget& target, const std::vector<sf::Vertex>& verts, const sf::View& view,
		const sf::BlendMode& blend, const sf::Texture* texture) const;
};

// Call from inside any tab's draw()
void draw_backdrop_ui();