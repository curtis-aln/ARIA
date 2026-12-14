#pragma once

// ── stained brightfield ──────────────────────────────────────────────────
struct Dye
{
	const char* name;
	Rgb a;   // transmittance colour at full density, dye A (cores)
	Rgb b;   // dye B (bodies)
};

[[nodiscard]] inline const std::array<Dye, 6>& dye_table()
{
	static const std::array<Dye, 6> table{ {
		{ "H&E",{ 0.30f, 0.28f, 0.65f },{ 0.95f, 0.42f, 0.62f } },
		{ "Methylene blue",{ 0.15f, 0.45f, 0.85f },{ 0.55f, 0.75f, 0.95f } },
		{ "Gram",{ 0.32f, 0.14f, 0.58f },{ 0.92f, 0.32f, 0.38f } },
		{ "Giemsa",{ 0.36f, 0.22f, 0.62f },{ 0.72f, 0.55f, 0.82f } },
		{ "Lugol",{ 0.35f, 0.18f, 0.04f },{ 0.78f, 0.58f, 0.22f } },
		{ "Neutral red",{ 0.80f, 0.15f, 0.25f },{ 0.95f, 0.50f, 0.55f } },
	} };
	return table;
}

// Custom (or anything out of range) falls back to H&E; the UI supplies its own colours for Custom.
[[nodiscard]] inline const Dye& dye_of(const StainPreset p)
{
	const int i = static_cast<int>(p);
	return dye_table()[(i >= 0 && i < static_cast<int>(dye_table().size())) ? static_cast<std::size_t>(i) : 0];
}

// Beer-Lambert: transmitted = exp(-k), so k = -ln(T). T is clamped so a fully opaque dye stays finite.
[[nodiscard]] inline Rgb stain_absorbance(const Rgb T)
{
	const auto k = [](const float t) { return -std::log(std::clamp(t, 0.02f, 1.f)); };
	return { k(T.r), k(T.g), k(T.b) };
}

struct StainParams
{
	float strength = 1.3f;
	float vibrance = 1.25f;
	float edge_dark = 0.6f;
	float core_lo = 0.45f, core_hi = 0.80f;
	float body_lo = 0.08f, body_hi = 0.35f;
	Rgb   kA{ 0.f, 0.f, 0.f };     // absorbance of dye A (use stain_absorbance)
	Rgb   kB{ 0.f, 0.f, 0.f };
	Rgb   light{ 0.96f, 0.94f, 0.90f };
};


struct Bands { float core, body; };

// Cores take dye A; the dimmer glow around them takes dye B. They never overlap: core + body <= 1.
[[nodiscard]] inline Bands stain_bands(const float L, const StainParams& p)
{
	const float core = smoothstep(p.core_lo, p.core_hi, L);
	const float body = smoothstep(p.body_lo, p.body_hi, L) * (1.f - core);
	return { core, body };
}

// edge = max(L - ring, 0): the thin dark membrane line. amountA/B are the dye-in progress (0 = unstained).
[[nodiscard]] inline Rgb stain_transmit(const float L, const float edge, const float amountA, const float amountB, const StainParams& p)
{
	const Bands b = stain_bands(L, p);
	const auto channel = [&](const float ka, const float kb)
		{
			return (ka * b.core * amountA + kb * b.body * amountB) * p.strength + edge * p.edge_dark;
		};
	const Rgb t{ p.light.r * std::exp(-channel(p.kA.r, p.kB.r)),
				 p.light.g * std::exp(-channel(p.kA.g, p.kB.g)),
				 p.light.b * std::exp(-channel(p.kA.b, p.kB.b)) };
	// Vibrance pushes away from a neutral of the same brightness *in the lamp's colour*, so an undyed pixel comes
	// out as exactly the light colour for any vibrance (a plain grey neutral would tint the whole field).
	const float tl = luma3(t);
	const Rgb neutral = scale(p.light, tl / std::max(luma3(p.light), 0.001f));
	return clamp01(mix(neutral, t, p.vibrance));
}