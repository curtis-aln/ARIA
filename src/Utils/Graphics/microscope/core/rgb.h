#pragma once

struct Rgb { 
	float r, g, b; 
};


[[nodiscard]] inline Rgb   clamp01(const Rgb c) { return { std::clamp(c.r, 0.f, 1.f), std::clamp(c.g, 0.f, 1.f), std::clamp(c.b, 0.f, 1.f) }; }

[[nodiscard]] inline float luma3(const Rgb c) { return 0.299f * c.r + 0.587f * c.g + 0.114f * c.b; }

[[nodiscard]] inline float mixf(const float a, const float b, const float t) { return a + (b - a) * t; }
[[nodiscard]] inline Rgb   mix(const Rgb a, const Rgb b, const float t) { return { mixf(a.r, b.r, t), mixf(a.g, b.g, t), mixf(a.b, b.b, t) }; }
[[nodiscard]] inline Rgb   scale(const Rgb c, const float s) { return { c.r * s, c.g * s, c.b * s }; }

// GLSL smoothstep is undefined for edge0 >= edge1, so that case is a plain step here.
[[nodiscard]] inline float smoothstep(const float a, const float b, const float x)
{
	if (!(b > a))
		return x >= b ? 1.f : 0.f;
	const float t = std::clamp((x - a) / (b - a), 0.f, 1.f);
	return t * t * (3.f - 2.f * t);
}
