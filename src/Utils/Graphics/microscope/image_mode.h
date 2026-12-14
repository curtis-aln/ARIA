#pragma once

// Pure maths for the imaging modes (darkfield, fluorescence, phase contrast, stained brightfield).
// No SFML, no ImGui, so it can be tested with plain g++.
//
// Every function mirrors the GLSL planned for post_fx.h line by line. The shader cannot be run in a test,
// so this CPU version is the reference the shader is checked against: when the shader and this disagree,
// fix the shader.

#include <algorithm>
#include <array>
#include <cmath>

enum class ImagingMode : int { Standard, Darkfield, Fluorescence, PhaseContrast, StainedBrightfield };
enum class FluorCube : int { DAPI, FITC, TRITC, Cy5, Multi };
enum class StainPreset : int { HE, MethyleneBlue, Gram, Giemsa, Lugol, NeutralRed, Custom };

struct Rgb { float r, g, b; };

// Resolved per frame, read by Simulation, PostFx, DepthBackdrop and the HUD.
// Standard resolves to the identity: nothing is overridden and every multiplier is 1.
struct ImagingStyle
{
	ImagingMode mode = ImagingMode::Standard;
	bool  override_clear = false;
	Rgb   clear{ 0.f, 0.f, 0.f };               // used only when override_clear
	float backdrop_gain = 1.f;                  // multiplies BackdropSettings::intensity
	Rgb   backdrop_tint{ 1.f, 1.f, 1.f };       // multiplies the backdrop palette
	bool  backdrop_tint_active = false;
	float vignette_mul = 1.f;                   // multiplies vignette strength
	float grain_mul = 1.f;                      // multiplies LensSettings::grain when lens effects are on
	float stain_a = 1.f, stain_b = 1.f;         // stained brightfield: dye-in progress per dye
	float bleach = 1.f;                         // fluorescence signal multiplier, 1 = fresh
	const char* label = "";                     // HUD text, "" = none (ASCII only: the UI font may lack symbols)
	Rgb   hud_colour{ 0.86f, 0.92f, 0.88f };
};

namespace imaging_mode
{
	// ── small helpers (GLSL equivalents) ─────────────────────────────────────
	[[nodiscard]] inline float luma3(const Rgb c) { return 0.299f * c.r + 0.587f * c.g + 0.114f * c.b; }

	// GLSL smoothstep is undefined for edge0 >= edge1, so that case is a plain step here.
	[[nodiscard]] inline float smoothstep(const float a, const float b, const float x)
	{
		if (!(b > a))
			return x >= b ? 1.f : 0.f;
		const float t = std::clamp((x - a) / (b - a), 0.f, 1.f);
		return t * t * (3.f - 2.f * t);
	}

	[[nodiscard]] inline float mixf(const float a, const float b, const float t) { return a + (b - a) * t; }
	[[nodiscard]] inline Rgb   mix(const Rgb a, const Rgb b, const float t) { return { mixf(a.r, b.r, t), mixf(a.g, b.g, t), mixf(a.b, b.b, t) }; }
	[[nodiscard]] inline Rgb   scale(const Rgb c, const float s) { return { c.r * s, c.g * s, c.b * s }; }
	[[nodiscard]] inline Rgb   add(const Rgb a, const Rgb b) { return { a.r + b.r, a.g + b.g, a.b + b.b }; }
	[[nodiscard]] inline Rgb   clamp01(const Rgb c) { return { std::clamp(c.r, 0.f, 1.f), std::clamp(c.g, 0.f, 1.f), std::clamp(c.b, 0.f, 1.f) }; }

	// The scene clear colour is subtracted first so "no light" is exactly zero (phase contrast, stained brightfield).
	[[nodiscard]] inline Rgb remove_background(const Rgb col, const Rgb bg)
	{
		return { std::max(col.r - bg.r, 0.f), std::max(col.g - bg.g, 0.f), std::max(col.b - bg.b, 0.f) };
	}

	struct HueSat { float h, s; };   // h in [0, 1), s in [0, 1]

	[[nodiscard]] inline HueSat rgb_to_hue(const Rgb c)
	{
		const float mx = std::max({ c.r, c.g, c.b });
		const float mn = std::min({ c.r, c.g, c.b });
		const float d = mx - mn;
		if (d < 1e-6f)
			return { 0.f, 0.f };

		float h = 0.f;
		if (mx == c.r)      h = std::fmod((c.g - c.b) / d, 6.f);
		else if (mx == c.g) h = (c.b - c.r) / d + 2.f;
		else                h = (c.r - c.g) / d + 4.f;
		h /= 6.f;
		if (h < 0.f)
			h += 1.f;
		if (h >= 1.f)
			h -= 1.f;
		return { h, mx > 0.f ? d / mx : 0.f };
	}

	// Piecewise-linear ramp: black -> c0 at 0.35 -> c1 at 0.75 -> c2 at 1.
	inline constexpr float k_ramp_mid0 = 0.35f;
	inline constexpr float k_ramp_mid1 = 0.75f;

	[[nodiscard]] inline Rgb ramp3(float v, const Rgb c0, const Rgb c1, const Rgb c2)
	{
		v = std::clamp(v, 0.f, 1.f);
		if (v < k_ramp_mid0)
			return scale(c0, v / k_ramp_mid0);
		if (v < k_ramp_mid1)
			return mix(c0, c1, (v - k_ramp_mid0) / (k_ramp_mid1 - k_ramp_mid0));
		return mix(c1, c2, (v - k_ramp_mid1) / (1.f - k_ramp_mid1));
	}


	// ── darkfield ────────────────────────────────────────────────────────────
	struct DarkfieldParams
	{
		float rim_gain = 2.2f;
		float body_gain = 0.35f;
		float glow_gain = 0.35f;
		float hue_keep = 0.25f;                       // how much of the original hue survives the cool ramp
		Rgb   c0{ 0.05f, 0.12f, 0.35f };              // ramp stops at 0.35 / 0.75 / 1.0
		Rgb   c1{ 0.55f, 0.78f, 1.00f };
		Rgb   c2{ 1.00f, 1.00f, 1.00f };
	};

	// L = luma of the pixel, ring = mean luma of its neighbourhood (the 12-tap disc in the shader).
	[[nodiscard]] inline float darkfield_value(const float L, const float ring, const DarkfieldParams& p)
	{
		const float rim = std::max(L - ring, 0.f) * p.rim_gain;   // stands out from its surroundings
		const float body = L * p.body_gain;                       // interiors muted
		const float glow = ring * p.glow_gain;                    // soft bloom
		return std::clamp(body + rim + glow, 0.f, 1.f);
	}

	[[nodiscard]] inline Rgb darkfield_colour(const Rgb col, const float L, const float ring, const DarkfieldParams& p)
	{
		const float v = darkfield_value(L, ring, p);
		const Rgb tinted = ramp3(v, p.c0, p.c1, p.c2);
		const Rgb keep = scale(col, v / std::max(L, 0.001f));
		return clamp01(mix(tinted, keep, p.hue_keep));
	}


	// ── fluorescence ─────────────────────────────────────────────────────────
	// Display colours of the emission filters.
	inline constexpr Rgb k_cube_dapi{ 0.25f, 0.45f, 1.00f };
	inline constexpr Rgb k_cube_fitc{ 0.20f, 1.00f, 0.45f };
	inline constexpr Rgb k_cube_tritc{ 1.00f, 0.35f, 0.20f };
	inline constexpr Rgb k_cube_cy5{ 1.00f, 0.20f, 0.85f };

	[[nodiscard]] inline Rgb cube_colour(const FluorCube cube)
	{
		switch (cube)
		{
		case FluorCube::DAPI:  return k_cube_dapi;
		case FluorCube::TRITC: return k_cube_tritc;
		case FluorCube::Cy5:   return k_cube_cy5;
		case FluorCube::FITC:
		case FluorCube::Multi: break;
		}
		return k_cube_fitc;
	}

	// The three channels used by the Multi cube, in channel order.
	[[nodiscard]] inline std::array<Rgb, 3> multi_cube_colours() { return { k_cube_fitc, k_cube_dapi, k_cube_tritc }; }

	struct FluorParams
	{
		float gain = 1.6f;
		float gamma = 0.8f;
		float noise = 0.08f;
		bool  multichannel = false;
		std::array<Rgb, 3>   emit{ k_cube_fitc, k_cube_fitc, k_cube_fitc };   // c0..c2
		std::array<float, 3> hue_centre{ 0.33f, 0.62f, 0.00f };               // hue windows, in [0, 1)
		float hue_width = 0.1667f;                                            // about 60 degrees
	};

	// Photobleaching: 1 when fresh, decays with exposure, never below `floor`. tau <= 0 means bleaching is off.
	[[nodiscard]] inline float bleach_factor(const float exposure_s, const float tau, float floor)
	{
		if (!(tau > 0.f))
			return 1.f;
		floor = std::clamp(floor, 0.f, 1.f);
		return floor + (1.f - floor) * std::exp(-std::max(exposure_s, 0.f) / tau);
	}

	[[nodiscard]] inline float fluor_signal(const float L, const float gain, const float gamma, const float bleach)
	{
		return std::pow(std::max(L, 0.f), gamma) * gain * bleach;
	}

	// Hue windows -> channel weights. Always sums to 1: anything not claimed by a window (grey, white-hot
	// highlights, unmatched hues) goes to channel 0, so bright cores never vanish and the result is continuous.
	// Distances are circular, so there is no seam at the 0/1 hue wrap.
	[[nodiscard]] inline std::array<float, 3> fluor_weights(const HueSat hs, const std::array<float, 3>& centre, const float width)
	{
		const float gate = smoothstep(0.12f, 0.30f, hs.s);
		std::array<float, 3> w{};
		float sum = 0.f;
		for (std::size_t i = 0; i < 3; ++i)
		{
			float d = std::fabs(hs.h - centre[i]);
			d = std::min(d, 1.f - d);
			w[i] = (1.f - smoothstep(0.f, width, d)) * gate;
			sum += w[i];
		}
		if (sum > 1.f)
		{
			for (float& x : w)
				x /= sum;
			sum = 1.f;
		}
		w[0] += 1.f - sum;
		return w;
	}

	// noise_sample is a uniform random value in [-0.5, 0.5], the same hash the grain uses.
	[[nodiscard]] inline Rgb fluor_colour(const float L, const HueSat hs, const FluorParams& p, const float bleach, const float noise_sample)
	{
		const float sig = fluor_signal(L, p.gain, p.gamma, bleach);
		const std::array<float, 3> w = p.multichannel ? fluor_weights(hs, p.hue_centre, p.hue_width) : std::array<float, 3>{ 1.f, 0.f, 0.f };
		const Rgb emit = add(add(scale(p.emit[0], w[0]), scale(p.emit[1], w[1])), scale(p.emit[2], w[2]));
		// Shot noise grows with the square root of the signal; the small floor keeps dark areas alive.
		const float n = noise_sample * p.noise * std::sqrt(sig + 0.02f);
		return clamp01(scale(emit, sig + n));
	}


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

	[[nodiscard]] inline StainParams make_stain_params(const Dye& d)
	{
		StainParams p;
		p.kA = stain_absorbance(d.a);
		p.kB = stain_absorbance(d.b);
		return p;
	}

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


	// ── style per mode ───────────────────────────────────────────────────────
	[[nodiscard]] inline const char* label(const ImagingMode mode, const FluorCube cube, const StainPreset dye)
	{
		static constexpr const char* k_fluor[5] = { "FLUORESCENCE - DAPI", "FLUORESCENCE - FITC", "FLUORESCENCE - TRITC",
													"FLUORESCENCE - Cy5", "FLUORESCENCE - MULTI" };
		static constexpr const char* k_stain[7] = { "STAINED - H&E", "STAINED - METHYLENE BLUE", "STAINED - GRAM", "STAINED - GIEMSA",
													"STAINED - LUGOL", "STAINED - NEUTRAL RED", "STAINED - CUSTOM" };
		switch (mode)
		{
		case ImagingMode::Standard:           return "";
		case ImagingMode::Darkfield:          return "DARKFIELD";
		case ImagingMode::Fluorescence:       return k_fluor[std::clamp(static_cast<int>(cube), 0, 4)];
		case ImagingMode::PhaseContrast:      return "PHASE CONTRAST - Ph2";
		case ImagingMode::StainedBrightfield: return k_stain[std::clamp(static_cast<int>(dye), 0, 6)];
		}
		return "";
	}

	// Scene-side hooks for each mode (see the plan, 5.3). Standard is the identity.
	[[nodiscard]] inline ImagingStyle resolve_style(const ImagingMode mode, const FluorCube cube = FluorCube::FITC,
		const StainPreset dye = StainPreset::HE)
	{
		ImagingStyle s;
		s.mode = mode;
		s.label = label(mode, cube, dye);

		switch (mode)
		{
		case ImagingMode::Standard:
			break;

		case ImagingMode::Darkfield:
			s.override_clear = true;
			s.clear = { 3.f / 255.f, 4.f / 255.f, 7.f / 255.f };
			s.backdrop_gain = 0.6f;
			s.backdrop_tint = { 0.80f, 0.90f, 1.00f };
			s.backdrop_tint_active = true;
			s.hud_colour = { 1.00f, 1.00f, 1.00f };
			break;

		case ImagingMode::Fluorescence:
			s.override_clear = true;
			s.backdrop_gain = 0.25f;
			s.backdrop_tint = { 0.35f, 0.55f, 0.15f };   // faint autofluorescence haze
			s.backdrop_tint_active = true;
			s.grain_mul = 0.5f;                          // the mode has its own noise
			s.hud_colour = { 0.75f, 1.00f, 0.80f };
			break;

		case ImagingMode::PhaseContrast:
			s.override_clear = true;
			s.backdrop_gain = 0.5f;
			s.vignette_mul = 0.6f;
			s.grain_mul = 0.7f;
			s.hud_colour = { 0.10f, 0.12f, 0.10f };      // dark ink on grey
			break;

		case ImagingMode::StainedBrightfield:
			s.override_clear = true;
			s.backdrop_gain = 0.4f;
			s.vignette_mul = 0.5f;
			s.grain_mul = 0.6f;
			s.hud_colour = { 0.15f, 0.10f, 0.18f };      // dark ink on the light field
			break;
		}
		return s;
	}
}