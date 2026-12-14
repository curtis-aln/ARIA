#include "backdrop_palette.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>
#include <simulation/settings/settings.h>

namespace
{
	constexpr float k_fallback_hue = 185.f;   // when the preset has no usable colour (Void Black)
}

namespace backdrop
{
	Hsv to_hsv(const sf::Color c)
	{
		const float r = static_cast<float>(c.r) / 255.f;
		const float g = static_cast<float>(c.g) / 255.f;
		const float b = static_cast<float>(c.b) / 255.f;
		const float mx = std::max({ r, g, b });
		const float d = mx - std::min({ r, g, b });

		float h = 0.f;
		if (d > 1e-6f)
		{
			if (mx == r)      h = std::fmod((g - b) / d, 6.f);
			else if (mx == g) h = (b - r) / d + 2.f;
			else              h = (r - g) / d + 4.f;
			h *= 60.f;
			if (h < 0.f)
				h += 360.f;
		}
		return { h, mx > 0.f ? d / mx : 0.f, mx };
	}

	sf::Color from_hsv(float h, const float s, const float v)
	{
		h = std::fmod(h, 360.f);
		if (h < 0.f)
			h += 360.f;

		const float c = v * s;
		const float x = c * (1.f - std::abs(std::fmod(h / 60.f, 2.f) - 1.f));
		const float m = v - c;
		const int   sector = static_cast<int>(h / 60.f) % 6;

		const float r[6] = { c, x, 0.f, 0.f, x, c };
		const float g[6] = { x, c, c, x, 0.f, 0.f };
		const float b[6] = { 0.f, 0.f, x, c, c, x };

		const auto byte = [](const float f) { return static_cast<std::uint8_t>(std::clamp(f * 255.f + 0.5f, 0.f, 255.f)); };
		return sf::Color(byte(r[sector] + m), byte(g[sector] + m), byte(b[sector] + m));
	}

	sf::Color lerp_color(const sf::Color a, const sf::Color b, const float t)
	{
		const auto ch = [t](const std::uint8_t x, const std::uint8_t y)
			{
				return static_cast<std::uint8_t>(static_cast<float>(x) + (static_cast<float>(y) - static_cast<float>(x)) * t + 0.5f);
			};
		return sf::Color(ch(a.r, b.r), ch(a.g, b.g), ch(a.b, b.b));
	}

	Palette make_palette(const double t)
	{
		const auto& presets = SimulationSettings::bg_presets;
		const int idx = std::clamp(SimulationSettings::bg_preset_index, 0, static_cast<int>(presets.size()) - 1);
		const std::vector<sf::Color>& stops = presets[idx].colors;
		const sf::Color accent = stops.size() > 1 ? stops[1] : SimulationSettings::window_color;

		Hsv hsv = to_hsv(accent);
		if (hsv.s < 0.12f || hsv.v < 0.08f)
			hsv = { k_fallback_hue, 0.6f, 0.4f };

		const float tide = static_cast<float>(14.0 * std::sin(t * 0.021) + 8.0 * std::sin(t * 0.0067 + 1.3));
		const float hue = hsv.h + tide;

		return Palette{ { from_hsv(hue, 0.36f, 1.f), from_hsv(hue + 38.f, 0.32f, 1.f), from_hsv(38.f + tide * 0.3f, 0.50f, 1.f) },
						from_hsv(hue, 0.75f, 1.f) };
	}

	std::array<sf::Color, 3> make_tints(const Palette& p, const float fog)
	{
		return { lerp_color(p.tint[0], p.fog, fog), lerp_color(p.tint[1], p.fog, fog), lerp_color(p.tint[2], p.fog, fog) };
	}
}