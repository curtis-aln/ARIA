#pragma once

#include <SFML/Graphics/Rect.hpp>
#include <SFML/Graphics/Texture.hpp>

// Procedural sprite atlas for the depth backdrop: every shape in a sharp and a soft (out of focus)
// variant. RGB is white and the shape lives in alpha, so vertex colour tints it directly.
enum class BackdropShape : int { Speck, Disc, Ring, Ghost, Wisp };

inline constexpr int      k_backdrop_shape_count = 5;
inline constexpr int      k_backdrop_softness_count = 2; // 0 = sharp, 1 = soft
inline constexpr unsigned k_backdrop_atlas_cell = 160;

// Needs a live GL context. Returns false if the texture could not be created.
bool build_backdrop_atlas(sf::Texture& out);

// Texel rectangle of one sprite, inset by a pixel so neighbours never bleed in.
sf::FloatRect backdrop_atlas_rect(int shape, int softness);
