#pragma once

// ── phase contrast ───────────────────────────────────────────────────────
struct PhaseParams
{
	float grey = 0.48f;
	float body_gain = 0.9f;
	float halo_gain = 1.6f;
	float shade_gain = 0.5f;
	float polarity = 1.f;            // +1: dark bodies on grey; -1: bright bodies
	Rgb   tint{ 1.f, 1.f, 1.f };     // filter: none / green / warm
};

// L = luma of the pixel (background removed), Li / Lo = mean luma at the inner / outer radius.
[[nodiscard]] inline float phase_value(const float L, const float Li, const float Lo, const PhaseParams& p)
{
	const float halo = std::max(Li - L, 0.f) * p.halo_gain;     // bright ring just outside an edge
	const float shade = std::max(Lo - Li, 0.f) * p.shade_gain;  // faint wide shade-off
	const float body = L * p.body_gain;
	return std::clamp(p.grey + p.polarity * (-body + halo + shade), 0.f, 1.f);
}

[[nodiscard]] inline Rgb phase_colour(const float L, const float Li, const float Lo, const PhaseParams& p)
{
	return clamp01(scale(p.tint, phase_value(L, Li, Lo, p)));
}
