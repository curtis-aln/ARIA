#include "backdrop_lens_dirt.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

#include "backdrop_atlas.h"
#include "backdrop_emit.h"
#include "backdrop_hash.h"

namespace
{
	constexpr int   k_ring_count = 14;
	constexpr int   k_smudge_count = 26;
	constexpr int   k_hair_count = 8;
	constexpr float k_two_pi = 6.2831853f;
	constexpr int   k_vignette_cells = 16;

	constexpr std::uint64_t k_dirt_seed = 0xd1127ull;

	float smoothstep(const float low, const float high, const float x)
	{
		const float t = std::clamp((x - low) / (high - low), 0.f, 1.f);
		return t * t * (3.f - 2.f * t);
	}

	struct DirtKind
	{
		BackdropShape shape;
		float size_min, size_max;   // fraction of the shorter window side
		float alpha;                // peak additive alpha at strength 1
	};

	DirtKind kind_of(const int i)
	{
		if (i < k_ring_count)
			return { BackdropShape::Ring, 0.12f, 0.45f, 0.07f };      // out of focus dust specks
		if (i < k_ring_count + k_smudge_count)
			return { BackdropShape::Disc, 0.08f, 0.40f, 0.05f };      // smudges
		return { BackdropShape::Wisp, 0.05f, 0.20f, 0.09f };          // hairs and fibres
	}
}

namespace backdrop
{
	void emit_lens_dirt(std::vector<sf::Vertex>& out, const sf::Vector2f window, const Palette& palette, const float strength)
	{
		if (strength <= 0.f)
			return;

		const float shorter_side = std::min(window.x, window.y);
		const sf::Color pale = lerp_color(sf::Color::White, palette.tint[0], 0.45f);
		const int total = k_ring_count + k_smudge_count + k_hair_count;

		for (int i = 0; i < total; ++i)
		{
			const DirtKind kind = kind_of(i);
			BackdropRng rng(backdrop_hash::mix(k_dirt_seed + static_cast<std::uint64_t>(i) * 7919ull));

			Instance in;
			in.screen = { rng.range(0.f, 1.f) * window.x, rng.range(0.f, 1.f) * window.y };
			const float roll = rng.next();
			in.size_px = (kind.size_min + (kind.size_max - kind.size_min) * roll * roll) * shorter_side;
			in.angle = rng.range(0.f, k_two_pi);
			in.shape = static_cast<int>(kind.shape);
			in.softness = 1;

			const float alpha = std::clamp(strength * kind.alpha * rng.range(0.4f, 1.f), 0.f, 1.f);
			const auto alpha_byte = static_cast<std::uint8_t>(alpha * 255.f + 0.5f);
			if (alpha_byte == 0)
				continue;

			sf::Color color = pale;
			color.a = alpha_byte;
			push_quad(out, in, color);
		}
	}

	void build_vignette(std::vector<sf::Vertex>& out, const sf::Vector2f window, const float strength)
	{
		if (strength <= 0.f)
			return;

		constexpr int n = k_vignette_cells;
		const auto colour_at = [&](const int ix, const int iy)
			{
				const float nx = (static_cast<float>(ix) / n - 0.5f) * 2.f;
				const float ny = (static_cast<float>(iy) / n - 0.5f) * 2.f;
				const float r = std::hypot(nx, ny) * 0.7071f;               // 0 at the centre, 1 in the corners
				const float falloff = smoothstep(0.30f, 1.f, r);
				const float uneven = 0.5f + 0.25f * (nx * 0.6f + ny * 0.8f); // slightly brighter towards one side
				const float v = std::clamp(1.f - strength * (0.75f * falloff * falloff + 0.12f * uneven), 0.f, 1.f);
				const auto byte = static_cast<std::uint8_t>(v * 255.f + 0.5f);
				return sf::Color(byte, byte, byte);
			};
		const auto vertex_at = [&](const int ix, const int iy)
			{
				return sf::Vertex{ .position = { window.x * static_cast<float>(ix) / n, window.y * static_cast<float>(iy) / n },
					.color = colour_at(ix, iy), .texCoords = {} };
			};

		for (int iy = 0; iy < n; ++iy)
			for (int ix = 0; ix < n; ++ix)
			{
				const sf::Vertex a = vertex_at(ix, iy), b = vertex_at(ix + 1, iy);
				const sf::Vertex c = vertex_at(ix + 1, iy + 1), d = vertex_at(ix, iy + 1);
				out.push_back(a); out.push_back(b); out.push_back(c);
				out.push_back(a); out.push_back(c); out.push_back(d);
			}
	}
}