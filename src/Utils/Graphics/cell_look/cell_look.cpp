#include "cell_look.h"

#include <SFML/Graphics/Color.hpp>
#include <SFML/Graphics/Image.hpp>
#include <cstdint>
#include <imgui.h>

namespace
{
	constexpr unsigned k_texture_size = 512;
}

bool build_cell_profile_texture(const CellProfile profile, sf::Texture& out, const CellSpecies species)
{
	const unsigned n = cell_profiles::is_tendon(profile) ? 256u : k_texture_size;

	const float extent = cell_profiles::extent(profile, species);
	const float inv = 2.f * extent / static_cast<float>(n);

	sf::Image image({ n, n }, sf::Color::Transparent);
	for (unsigned y = 0; y < n; ++y)
		for (unsigned x = 0; x < n; ++x)
		{
			const float u = (static_cast<float>(x) + 0.5f) * inv - extent;
			const float v = (static_cast<float>(y) + 0.5f) * inv - extent;
			const auto s = static_cast<std::uint8_t>(cell_profiles::value(profile, u, v, species) * 255.f + 0.5f);

			image.setPixel({ x, y }, profile == CellProfile::Absorb ? sf::Color(s, s, s, 255) : sf::Color(255, 255, 255, s));
		}

	if (!out.loadFromImage(image))
		return false;

	out.setSmooth(true);
	static_cast<void>(out.generateMipmap()); // only stops shimmer when small, so failing is not fatal
	return true;
}

sf::BlendMode cell_profile_blend(const CellProfile profile)
{
	using F = sf::BlendMode::Factor;
	using E = sf::BlendMode::Equation;

	if (profile == CellProfile::Absorb) // dst.rgb *= 1 - src.rgb, destination alpha untouched
		return sf::BlendMode(F::Zero, F::OneMinusSrcColor, E::Add, F::Zero, F::One, E::Add);

	if (profile == CellProfile::TendonSolid)
		return sf::BlendAlpha;

	return sf::BlendAdd;
}
