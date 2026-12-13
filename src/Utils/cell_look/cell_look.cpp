#include "cell_look.h"

#include <SFML/Graphics/Color.hpp>
#include <SFML/Graphics/Image.hpp>
#include <cstdint>
#include <imgui.h>

namespace
{
	constexpr unsigned k_texture_size = 512;
}

bool build_cell_profile_texture(const CellProfile profile, sf::Texture& out)
{
	constexpr unsigned n = k_texture_size;
	const float extent = cell_profiles::extent(profile);
	const float inv = 2.f * extent / static_cast<float>(n);

	sf::Image image({ n, n }, sf::Color::Transparent);
	for (unsigned y = 0; y < n; ++y)
		for (unsigned x = 0; x < n; ++x)
		{
			const float u = (static_cast<float>(x) + 0.5f) * inv - extent;
			const float v = (static_cast<float>(y) + 0.5f) * inv - extent;
			const auto s = static_cast<std::uint8_t>(cell_profiles::value(profile, u, v) * 255.f + 0.5f);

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
	return sf::BlendAdd;
}


void draw_cell_look_ui()
{
	using S = CellLookSettings;
	ImGui::SeparatorText("Cell look");

	ImGui::SliderFloat("Absorption", &S::absorb, 0.f, 0.8f);
	ImGui::SetItemTooltip("How much light a cell removes from what is behind it, tinted by the cell's colour.");
	ImGui::SliderFloat("Body glow", &S::body_glow, 0.f, 3.f);
	ImGui::SetItemTooltip("Faint scattered light from the inside of the cell, and its soft halo.");
	ImGui::SliderFloat("Membrane glow", &S::rim_glow, 0.f, 2.f);
	ImGui::SetItemTooltip("The bright ring at the cell edge, where scattering is strongest.");
	ImGui::SliderFloat("Membrane whiten", &S::rim_whiten, 0.f, 1.f);
	ImGui::Checkbox("Membrane uses outer colour", &S::rim_uses_outer);
	ImGui::SetItemTooltip("Off: a lightened version of the inner colour. On: the cell's outer colour (needs to be bright to show).");

	ImGui::Checkbox("Glowing tendons", &S::soft_tendons);
	ImGui::BeginDisabled(!S::soft_tendons);
	ImGui::SliderFloat("Tendon glow", &S::tendon_glow, 0.f, 2.f);
	ImGui::EndDisabled();
}