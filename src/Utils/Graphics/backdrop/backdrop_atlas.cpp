#include "backdrop_atlas.h"

#include <SFML/Graphics/Color.hpp>
#include <SFML/Graphics/Image.hpp>
#include <SFML/System/Vector2.hpp>
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace
{
	constexpr float k_pi = 3.14159265f;

	float smooth(const float a, const float b, const float x)
	{
		const float t = std::clamp((x - a) / (b - a), 0.f, 1.f);
		return t * t * (3.f - 2.f * t);
	}

	float gauss(const float x, const float sigma)
	{
		const float q = x / sigma;
		return std::exp(-q * q);
	}

	float disc(const float r, const float radius, const float edge) { return 1.f - smooth(radius - edge, radius + edge, r); }
	float ring(const float r, const float radius, const float width) { return gauss(r - radius, width); }
	float dist(const sf::Vector2f a, const sf::Vector2f b) { return std::hypot(a.x - b.x, a.y - b.y); }

	// A wavy thread running left to right, thinning out at both ends. Distance is measured to a
	// polyline, so thin sharp threads stay continuous.
	float filament(const sf::Vector2f p, const float amp, const float phase, const float half_len, const float width)
	{
		constexpr int k_segments = 40;
		const auto curve = [&](const float t)
		{
			return sf::Vector2f{ -half_len + 2.f * half_len * t,
				amp * std::sin(k_pi * 1.7f * t + phase) * (0.5f + 0.5f * t) };
		};

		sf::Vector2f prev = curve(0.f);
		float best = 1e9f;
		float best_t = 0.f;
		for (int i = 1; i <= k_segments; ++i)
		{
			const sf::Vector2f cur = curve(static_cast<float>(i) / static_cast<float>(k_segments));
			const sf::Vector2f seg = cur - prev;
			const sf::Vector2f rel = p - prev;
			const float len2 = seg.x * seg.x + seg.y * seg.y;
			const float h = std::clamp((rel.x * seg.x + rel.y * seg.y) / len2, 0.f, 1.f);

			const float d = dist(p, prev + seg * h);
			if (d < best)
			{
				best = d;
				best_t = (static_cast<float>(i - 1) + h) / static_cast<float>(k_segments);
			}
			prev = cur;
		}
		return gauss(best, width) * std::pow(std::sin(k_pi * best_t), 0.7f);
	}

	// p is in [-1, 1] across the cell; returns alpha in [0, 1]
	float shape_alpha(const BackdropShape shape, const sf::Vector2f p, const bool soft)
	{
		const float r = std::hypot(p.x, p.y);

		switch (shape)
		{
		case BackdropShape::Speck:
			return soft ? gauss(r, 0.30f) : gauss(r, 0.10f) + 0.30f * gauss(r, 0.30f);

		case BackdropShape::Disc:
			return soft ? gauss(r, 0.34f) : 0.85f * disc(r, 0.52f, 0.04f) + 0.15f * gauss(r, 0.30f);

		case BackdropShape::Ring: // out of focus highlight: bright rim, faint fill
			return soft ? ring(r, 0.54f, 0.13f) + 0.20f * disc(r, 0.54f, 0.18f)
				: ring(r, 0.54f, 0.045f) + 0.14f * disc(r, 0.54f, 0.03f);

		case BackdropShape::Ghost: // membrane, faint cytoplasm, nucleus and two organelles
		{
			const float membrane = 0.9f * ring(r, 0.58f, soft ? 0.10f : 0.035f);
			const float fill = 0.10f * disc(r, 0.58f, soft ? 0.12f : 0.03f);
			const float nucleus = (soft ? 0.45f : 0.70f) * gauss(dist(p, { -0.14f, 0.09f }), soft ? 0.17f : 0.10f);
			const float dot_a = 0.35f * gauss(dist(p, { 0.24f, -0.20f }), soft ? 0.08f : 0.045f);
			const float dot_b = 0.30f * gauss(dist(p, { 0.12f, 0.30f }), soft ? 0.07f : 0.040f);
			return membrane + fill + nucleus + dot_a + dot_b;
		}

		case BackdropShape::Wisp:
		{
			const float width = soft ? 0.09f : 0.03f;
			return std::max(filament(p, 0.26f, 0.4f, 0.82f, width), 0.6f * filament(p, 0.15f, 2.2f, 0.55f, width * 0.8f));
		}
		}
		return 0.f;
	}
}


bool build_backdrop_atlas(sf::Texture& out)
{
	constexpr unsigned cell = k_backdrop_atlas_cell;
	const float inv = 2.f / static_cast<float>(cell);

	sf::Image image({ cell * k_backdrop_shape_count, cell * k_backdrop_softness_count }, sf::Color::Transparent);

	for (int soft = 0; soft < k_backdrop_softness_count; ++soft)
		for (int shape = 0; shape < k_backdrop_shape_count; ++shape)
			for (unsigned y = 0; y < cell; ++y)
				for (unsigned x = 0; x < cell; ++x)
				{
					const sf::Vector2f p{ (static_cast<float>(x) + 0.5f) * inv - 1.f, (static_cast<float>(y) + 0.5f) * inv - 1.f };

					// Every shape fades to zero before the cell edge so mipmaps never smear neighbours together.
					const float edge = 1.f - smooth(0.84f, 0.98f, std::max(std::abs(p.x), std::abs(p.y)));
					const float a = std::clamp(shape_alpha(static_cast<BackdropShape>(shape), p, soft == 1) * edge, 0.f, 1.f);

					image.setPixel({ static_cast<unsigned>(shape) * cell + x, static_cast<unsigned>(soft) * cell + y },
						sf::Color(255, 255, 255, static_cast<std::uint8_t>(a * 255.f + 0.5f)));
				}

	if (!out.loadFromImage(image))
		return false;

	out.setSmooth(true);
	static_cast<void>(out.generateMipmap()); // mipmaps only stop shimmer when small, so failing is not fatal
	return true;
}

sf::FloatRect backdrop_atlas_rect(const int shape, const int softness)
{
	constexpr float cell = static_cast<float>(k_backdrop_atlas_cell);
	return { { static_cast<float>(shape) * cell + 1.f, static_cast<float>(softness) * cell + 1.f },
			 { cell - 2.f, cell - 2.f } };
}
