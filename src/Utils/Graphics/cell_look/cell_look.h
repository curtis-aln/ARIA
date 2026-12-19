#pragma once

#include <SFML/Graphics/BlendMode.hpp>
#include <SFML/Graphics/Texture.hpp>

#include "cell_profiles.h"

using CellProfile = cell_profiles::Kind;
using CellSpecies = cell_profiles::Species;


// Per entity kind multipliers on the passes below
struct SpeciesLook
{
	float absorb = 1.f;       // x absorb, 0 skips the pass
	float body_glow = 1.f;    // x body_glow
	float rim_glow = 1.f;     // x rim_glow
	float rim_whiten = 1.f;   // x rim_whiten
};

// User-facing knobs for how cells and tendons are lit. Render thread only, like BackdropSettings.
//
// Cells are drawn as three optical passes over the backdrop instead of opaque discs: they absorb a little of the light
// behind them, glow faintly from inside, and scatter strongly at the membrane. All of it interacts with whatever is
// already on screen, so the backdrop shows through and overlapping cells add up like light does.
struct CellLookSettings
{
	inline static float absorb = 0.30f;        // light removed behind a cell, tinted by its colour (0 = none)
	inline static float body_glow = 2.3f;      // strength of the interior glow and halo
	inline static float rim_glow = 0.5f;       // strength of the membrane ring
	inline static float rim_whiten = 0.12f;    // how far the ring is pushed towards white
	inline static bool  rim_uses_outer = false; // true: tint the ring with the cell's outer colour, false: a lightened inner colour

	inline static bool  soft_tendons = true;   // glowing ribbons instead of flat bars
	inline static float tendon_glow = 1.5f;    // strength of the ribbons

	inline static float tendon_end_fade = .1f; // 1 = soft tendons fade to nothing at the cell centre, 0 = full strength

	inline static SpeciesLook cells{};
	inline static SpeciesLook matter{ 4.0f, 2.0f, 4.0f, 1.f };
	inline static SpeciesLook food{ 2.5f, 0.8f, 0.6f, 1.6f };
};

// Needs a live GL context. Returns false if the texture could not be created.
// Absorb stores its strength in RGB (it is applied as dst *= 1 - rgb), Body and Rim store it in alpha over white.
bool build_cell_profile_texture(CellProfile profile, sf::Texture& out, CellSpecies species = CellSpecies::Cell);

// How a pass is combined with what is already on screen.
sf::BlendMode cell_profile_blend(CellProfile profile);

