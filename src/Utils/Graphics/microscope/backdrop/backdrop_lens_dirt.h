#pragma once

#include <SFML/Graphics/Vertex.hpp>
#include <SFML/System/Vector2.hpp>
#include <vector>

#include "backdrop_palette.h"

// Effects of the instrument rather than the sample: fixed to the screen, they never move with the camera
// or the zoom. Render thread only.
namespace backdrop
{
	// Faint dust rings, smudges and hairs on the lens, as additive sprites in pixel space (atlas texture).
	// Placed from fixed seeds as fractions of the window, so a resize keeps the same pattern.
	void emit_lens_dirt(std::vector<sf::Vertex>& out, sf::Vector2f window, const Palette& palette, float strength);

	// Darker corners and a slight gradient across the field, as a coarse grid of vertices with no texture.
	// Draw it with a multiply blend (see DepthBackdrop).
	void build_vignette(std::vector<sf::Vertex>& out, sf::Vector2f window, float strength);
}