#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

// The radial profiles of the three optical passes a cell is drawn with, as pure maths with no SFML in it.
//
//   Absorb  light removed from whatever is behind the cell. Thickest through the middle, like the chord through a
//           sphere (Beer-Lambert), and tinted by the cell's own colour so a green cell keeps the green light.
//   Body    faint scattered light from the cell interior plus a soft halo just outside it (additive).
//   Rim     the membrane: a thin bright ring at the edge where scattering is strongest, with a little bloom (additive).
//
// u and v are measured in cell radii from the cell centre, so the cell edge is at distance 1. A sprite covers
// [-extent, extent] on both axes, which leaves room for the halo outside the cell.


namespace cell_profiles
{
	enum class Kind { Absorb, Body, Rim, TendonSoft, TendonSolid };
	enum class Species { Cell, Matter, Food };

	inline constexpr float matter_wobble = 0.08f;   // how far a matter blob's silhouette strays from a circle

	[[nodiscard]] constexpr float extent(const Kind kind, const Species species = Species::Cell)
	{
		switch (kind)
		{
		case Kind::Absorb:     return species == Species::Matter ? 1.30f : 1.15f;
		case Kind::Body:       return species == Species::Cell ? 1.90f : species == Species::Matter ? 1.50f : 1.70f;
		case Kind::Rim:        return species == Species::Cell ? 1.60f : species == Species::Matter ? 1.35f : 1.50f;
		case Kind::TendonSoft:
		case Kind::TendonSolid: return 1.f;
		}
		return 1.f;
	}

	// absorb() is exactly zero beyond 0.97 radii, so the fan ring can be trimmed to there (matter's silhouette is larger)
	[[nodiscard]] constexpr float absorb_zero_radius(const Species species)
	{
		return species == Species::Matter ? 0.97f * (1.f + matter_wobble) : 0.97f;
	}

	[[nodiscard]] constexpr float extent(const Kind kind)
	{
		switch (kind)
		{
		case Kind::Absorb: return 1.15f;
		case Kind::Body:   return 1.90f;
		case Kind::Rim:    return 1.60f;
		case Kind::TendonSoft:
		case Kind::TendonSolid: return 1.f;
		}
		return 1.f;
	}

	[[nodiscard]] constexpr bool is_tendon(const Kind kind)
	{
		return kind == Kind::TendonSoft || kind == Kind::TendonSolid;
	}

	[[nodiscard]] inline float smooth(const float a, const float b, const float x)
	{
		const float t = std::clamp((x - a) / (b - a), 0.f, 1.f);
		return t * t * (3.f - 2.f * t);
	}

	[[nodiscard]] inline float gauss(const float x, const float sigma)
	{
		const float q = x / sigma;
		return std::exp(-q * q);
	}

	[[nodiscard]] inline float absorb(const float rn)
	{
		const float q = rn / 0.97f;
		return q < 1.f ? std::sqrt(1.f - q * q) : 0.f;
	}

	[[nodiscard]] inline float body(const float rn)
	{
		constexpr float edge_level = 0.30f;   // continuous with the halo at rn = 1
		if (rn < 1.f)
			return edge_level + 0.25f * (1.f - rn * rn);   // denser towards the middle
		return edge_level * gauss(rn - 1.f, 0.32f);
	}

	[[nodiscard]] inline float rim(const float rn)
	{
		return gauss(rn - 0.93f, 0.05f) + 0.28f * gauss(rn - 0.96f, 0.22f);
	}

	[[nodiscard]] inline float tendon_soft(const float rn) { return gauss(rn, 0.55f) * (1.f - smooth(0.70f, 1.f, rn)); }
	[[nodiscard]] inline float tendon_solid(const float rn) { return 1.f - smooth(0.93f, 1.f, rn); }

	// Strength in [0, 1] at (u, v). Fades to zero before the sprite edge so mipmaps never smear it.
	// periodic and smooth, within [-1, 1]
	[[nodiscard]] inline float outline_wobble(const float theta)
	{
		return 0.55f * std::sin(3.f * theta + 0.7f) + 0.30f * std::sin(5.f * theta + 2.1f) + 0.15f * std::sin(8.f * theta + 4.0f);
	}

	[[nodiscard]] inline float hash01(const int x, const int y)
	{
		uint32_t h = static_cast<uint32_t>(x) * 374761393u + static_cast<uint32_t>(y) * 668265263u;
		h = (h ^ (h >> 13)) * 1274126177u;
		return static_cast<float>((h ^ (h >> 16)) & 0xFFFFu) * (1.f / 65535.f);
	}

	[[nodiscard]] inline float value_noise(const float x, const float y)
	{
		const float fx0 = std::floor(x), fy0 = std::floor(y);
		const int xi = static_cast<int>(fx0), yi = static_cast<int>(fy0);
		const float sx = smooth(0.f, 1.f, x - fx0), sy = smooth(0.f, 1.f, y - fy0);

		const float a = hash01(xi, yi), b = hash01(xi + 1, yi), c = hash01(xi, yi + 1), d = hash01(xi + 1, yi + 1);
		const float top = a + (b - a) * sx, bottom = c + (d - c) * sx;
		return top + (bottom - top) * sy;
	}

	// Matter: an irregular, clumpy blob. rs is the radius normalised by the wobbling silhouette.
	[[nodiscard]] inline float matter_value(const Kind kind, const float u, const float v, const float rn)
	{
		const float rs = rn / (1.f + matter_wobble * outline_wobble(std::atan2(v, u)));
		const float clump = 0.6f * value_noise(u * 2.5f + 3.1f, v * 2.5f + 7.7f) + 0.4f * value_noise(u * 5.5f + 11.f, v * 5.5f + 2.f);

		switch (kind)
		{
		case Kind::Absorb: return absorb(rs) * (0.70f + 0.30f * clump);
		case Kind::Body:
		{
			constexpr float edge_level = 0.16f;
			if (rs < 1.f)
				return (edge_level + 0.10f * (1.f - rs * rs)) * (0.6f + 0.4f * clump);
			return edge_level * gauss(rs - 1.f, 0.16f);
		}
		case Kind::Rim:    return 0.7f * gauss(rs - 0.93f, 0.07f);
		default:           return 0.f;
		}
	}

	// Food: emissive (no absorb), a small hard bright core, a tight halo and a crisp ring
	[[nodiscard]] inline float food_value(const Kind kind, const float rn)
	{
		switch (kind)
		{
		case Kind::Body:
		{
			constexpr float level = 0.45f;
			if (rn < 1.f)
				return level + 0.55f * (1.f - smooth(0.25f, 0.55f, rn));
			return level * gauss(rn - 1.f, 0.18f);
		}
		case Kind::Rim: return gauss(rn - 0.95f, 0.025f) + 0.20f * gauss(rn - 0.97f, 0.12f);
		default:        return 0.f;
		}
	}

	[[nodiscard]] inline float cell_value(const Kind kind, const float rn)
	{
		switch (kind)
		{
		case Kind::Absorb: return absorb(rn);
		case Kind::Body:   return body(rn);
		case Kind::Rim:    return rim(rn);
		default:           return 0.f;
		}
	}

	// Strength in [0, 1] at (u, v). Fades to zero before the sprite edge so mipmaps never smear it.
	[[nodiscard]] inline float value(const Kind kind, const float u, const float v, const Species species = Species::Cell)
	{
		const float rn = std::hypot(u, v);

		if (is_tendon(kind))
			return std::clamp(kind == Kind::TendonSoft ? tendon_soft(rn) : tendon_solid(rn), 0.f, 1.f);

		const float ext = extent(kind, species);
		const float window = 1.f - smooth(0.80f * ext, 0.98f * ext, std::max(std::abs(u), std::abs(v)));

		float a = 0.f;
		switch (species)
		{
		case Species::Cell:   a = cell_value(kind, rn); break;
		case Species::Matter: a = matter_value(kind, u, v, rn); break;
		case Species::Food:   a = food_value(kind, rn); break;
		}
		return std::clamp(a * window, 0.f, 1.f);
	}
}