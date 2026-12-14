#pragma once
#include "imaging_settings.h"

// ── Settings -> the parameter structs of the pure maths (the CPU reference the shader mirrors) ─────────────────────
namespace imaging_fx
{
	// Keeps a band valid for GLSL smoothstep (edge0 < edge1).
	inline void make_band(float& lo, float& hi) { lo = std::clamp(lo, 0.f, 0.98f); hi = std::clamp(hi, lo + 0.01f, 1.f); }

	[[nodiscard]] inline DarkfieldParams darkfield()
	{
		using S = ImagingSettings;
		DarkfieldParams p;
		p.rim_gain = S::df_rim_gain; p.body_gain = S::df_body_gain; p.glow_gain = S::df_glow_gain; p.hue_keep = S::df_hue_keep;
		return p;
	}

	[[nodiscard]] inline imaging_mode::FluorParams fluorescence()
	{
		using S = ImagingSettings;
		const auto cube = static_cast<FluorCube>(std::clamp(S::fl_cube, 0, 4));
		imaging_mode::FluorParams p;
		p.gain = S::fl_gain; p.gamma = S::fl_gamma; p.noise = S::fl_noise;
		p.multichannel = cube == FluorCube::Multi;
		if (p.multichannel)
			p.emit = imaging_mode::multi_cube_colours();
		else
			p.emit.fill(imaging_mode::cube_colour(cube));
		return p;
	}

	[[nodiscard]] inline PhaseParams phase()
	{
		using S = ImagingSettings;
		PhaseParams p;
		p.grey = S::ph_grey; p.body_gain = S::ph_body_gain; p.halo_gain = S::ph_halo_gain; p.shade_gain = S::ph_shade_gain;
		p.polarity = S::ph_polarity < 0 ? -1.f : 1.f;
		static constexpr Rgb k_tint[3] = { { 1.f, 1.f, 1.f },{ 0.85f, 1.f, 0.8f },{ 1.f, 0.93f, 0.8f } };
		p.tint = k_tint[std::clamp(S::ph_filter, 0, 2)];
		return p;
	}

	// Phase radii in screen pixels at 1080p (the outer one is kept larger than the inner one).
	[[nodiscard]] inline float phase_r_in() { return std::max(ImagingSettings::ph_r_in_px, 0.5f); }
	[[nodiscard]] inline float phase_r_out() { return std::max(ImagingSettings::ph_r_out_px, phase_r_in() + 0.5f); }

	[[nodiscard]] inline Dye dye_custom()
	{
		using S = ImagingSettings;
		return { "Custom",{ S::st_custom_a[0], S::st_custom_a[1], S::st_custom_a[2] },{ S::st_custom_b[0], S::st_custom_b[1], S::st_custom_b[2] } };
	}

	[[nodiscard]] inline Dye dye()
	{
		using S = ImagingSettings;
		if (static_cast<StainPreset>(S::st_dye) == StainPreset::Custom)
			return dye_custom();
		return dye_of(static_cast<StainPreset>(S::st_dye));
	}

	[[nodiscard]] inline StainParams stain()
	{
		using S = ImagingSettings;
		StainParams p = imaging_mode::make_stain_params(dye());
		p.strength = S::st_strength; p.vibrance = S::st_vibrance; p.edge_dark = S::st_edge_dark;
		p.core_lo = S::st_core_lo; p.core_hi = S::st_core_hi; p.body_lo = S::st_body_lo; p.body_hi = S::st_body_hi;
		make_band(p.core_lo, p.core_hi);
		make_band(p.body_lo, p.body_hi);
		p.body_hi = std::min(p.body_hi, p.core_hi);
		p.body_lo = std::min(p.body_lo, p.body_hi - 0.01f);
		return p;
	}
}
