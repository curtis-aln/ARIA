#pragma once

#include <algorithm>
#include <cmath>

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

	[[nodiscard]] constexpr bool is_tendon(const Kind kind)
	{
		return kind == Kind::TendonSoft || kind == Kind::TendonSolid;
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
	[[nodiscard]] inline float value(const Kind kind, const float u, const float v)
	{
		const float rn = std::hypot(u, v);
		const float ext = extent(kind);
		const float window = is_tendon(kind) ? 1.f : 1.f - smooth(0.80f * ext, 0.98f * ext, std::max(std::abs(u), std::abs(v)));


		float a = 0.f;
		switch (kind)
		{
		case Kind::Absorb: a = absorb(rn); break;
		case Kind::Body:   a = body(rn);   break;
		case Kind::Rim:    a = rim(rn);    break;
		case Kind::TendonSoft:  a = tendon_soft(rn);  break;
		case Kind::TendonSolid: a = tendon_solid(rn); break;
		}
		return std::clamp(a * window, 0.f, 1.f);
	}
}