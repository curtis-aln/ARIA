#pragma once

#include "image_mode.h"

// Defaults live in one place so "Reset" and the settings can never drift from the initial values.
namespace imaging_defaults
{
	// darkfield
	inline constexpr float k_df_rim_gain = 2.2f, k_df_body_gain = 0.35f, k_df_glow_gain = 0.35f, k_df_edge_px = 2.0f, k_df_hue_keep = 0.25f;

	// fluorescence
	inline constexpr int   k_fl_cube = static_cast<int>(FluorCube::FITC);
	inline constexpr float k_fl_gain = 1.6f, k_fl_gamma = 0.8f, k_fl_noise = 0.08f;
	inline constexpr float k_fl_bleach_tau_s = 90.f, k_fl_bleach_floor = 0.35f, k_fl_flicker = 0.02f;

	// phase contrast
	inline constexpr float k_ph_grey = 0.48f, k_ph_body_gain = 0.9f, k_ph_halo_gain = 1.6f, k_ph_shade_gain = 0.5f;
	inline constexpr float k_ph_r_in_px = 2.f, k_ph_r_out_px = 6.f;
	inline constexpr int   k_ph_polarity = 1, k_ph_filter = 0;

	// stained brightfield
	inline constexpr int   k_st_dye = static_cast<int>(StainPreset::HE);
	inline constexpr float k_st_strength = 1.3f, k_st_vibrance = 1.25f, k_st_edge_dark = 0.6f, k_st_edge_px = 1.5f, k_st_stain_in_s = 3.f;
	inline constexpr float k_st_core_lo = 0.45f, k_st_core_hi = 0.80f, k_st_body_lo = 0.08f, k_st_body_hi = 0.35f;

	// instrument feel
	inline constexpr float k_turret_s = 0.45f;         // length of a mode change
	inline constexpr float k_turret_kick = 0.7f;       // how far the focus is thrown at the start of a mode change
	inline constexpr float k_counterstain_lag_s = 0.4f;
	inline constexpr float k_rest_recovery = 0.2f;     // photobleaching recovery rate while another mode is active
}

// User-facing knobs for the contrast method. Render thread only (written by the UI, read by the controller).
// The imaging mode is independent of LensSettings::enabled: it is a contrast method, not a lens imperfection.
struct ImagingSettings
{
	inline static ImagingMode mode = ImagingMode::Standard;

	// darkfield
	inline static float df_rim_gain = imaging_defaults::k_df_rim_gain, df_body_gain = imaging_defaults::k_df_body_gain;
	inline static float df_glow_gain = imaging_defaults::k_df_glow_gain, df_edge_px = imaging_defaults::k_df_edge_px;
	inline static float df_hue_keep = imaging_defaults::k_df_hue_keep;

	// fluorescence
	inline static int   fl_cube = imaging_defaults::k_fl_cube;
	inline static float fl_gain = imaging_defaults::k_fl_gain, fl_gamma = imaging_defaults::k_fl_gamma, fl_noise = imaging_defaults::k_fl_noise;
	inline static float fl_bleach_tau_s = imaging_defaults::k_fl_bleach_tau_s, fl_bleach_floor = imaging_defaults::k_fl_bleach_floor;
	inline static float fl_flicker = imaging_defaults::k_fl_flicker;

	// phase contrast
	inline static float ph_grey = imaging_defaults::k_ph_grey, ph_body_gain = imaging_defaults::k_ph_body_gain;
	inline static float ph_halo_gain = imaging_defaults::k_ph_halo_gain, ph_shade_gain = imaging_defaults::k_ph_shade_gain;
	inline static float ph_r_in_px = imaging_defaults::k_ph_r_in_px, ph_r_out_px = imaging_defaults::k_ph_r_out_px;
	inline static int   ph_polarity = imaging_defaults::k_ph_polarity;   // +1 dark bodies, -1 bright bodies
	inline static int   ph_filter = imaging_defaults::k_ph_filter;       // 0 none, 1 green, 2 warm

	// stained brightfield
	inline static int   st_dye = imaging_defaults::k_st_dye;
	inline static float st_strength = imaging_defaults::k_st_strength, st_vibrance = imaging_defaults::k_st_vibrance;
	inline static float st_edge_dark = imaging_defaults::k_st_edge_dark, st_edge_px = imaging_defaults::k_st_edge_px;
	inline static float st_stain_in_s = imaging_defaults::k_st_stain_in_s;
	inline static float st_core_lo = imaging_defaults::k_st_core_lo, st_core_hi = imaging_defaults::k_st_core_hi;
	inline static float st_body_lo = imaging_defaults::k_st_body_lo, st_body_hi = imaging_defaults::k_st_body_hi;
	inline static float st_custom_a[3] = { 0.30f, 0.28f, 0.65f };   // transmittance colours of the Custom dye
	inline static float st_custom_b[3] = { 0.95f, 0.42f, 0.62f };

	// One-shot requests from the UI, consumed by ImagingController. (The UI is a plain function with no access to the controller.)
	inline static bool restain_requested = false;
	inline static bool apply_dye_requested = false;
	inline static bool wash_requested = false;

	// Written by the controller for the UI's read-outs.
	inline static float exposure_display = 0.f;   // 0 = fresh sample, 1 = fully bleached

	static void reset_mode(const ImagingMode m)
	{
		namespace d = imaging_defaults;
		switch (m)
		{
		case ImagingMode::Darkfield:
			df_rim_gain = d::k_df_rim_gain; df_body_gain = d::k_df_body_gain; df_glow_gain = d::k_df_glow_gain;
			df_edge_px = d::k_df_edge_px; df_hue_keep = d::k_df_hue_keep;
			break;
		case ImagingMode::Fluorescence:
			fl_cube = d::k_fl_cube; fl_gain = d::k_fl_gain; fl_gamma = d::k_fl_gamma; fl_noise = d::k_fl_noise;
			fl_bleach_tau_s = d::k_fl_bleach_tau_s; fl_bleach_floor = d::k_fl_bleach_floor; fl_flicker = d::k_fl_flicker;
			break;
		case ImagingMode::PhaseContrast:
			ph_grey = d::k_ph_grey; ph_body_gain = d::k_ph_body_gain; ph_halo_gain = d::k_ph_halo_gain; ph_shade_gain = d::k_ph_shade_gain;
			ph_r_in_px = d::k_ph_r_in_px; ph_r_out_px = d::k_ph_r_out_px; ph_polarity = d::k_ph_polarity; ph_filter = d::k_ph_filter;
			break;
		case ImagingMode::StainedBrightfield:
			st_dye = d::k_st_dye; st_strength = d::k_st_strength; st_vibrance = d::k_st_vibrance; st_edge_dark = d::k_st_edge_dark;
			st_edge_px = d::k_st_edge_px; st_stain_in_s = d::k_st_stain_in_s;
			st_core_lo = d::k_st_core_lo; st_core_hi = d::k_st_core_hi; st_body_lo = d::k_st_body_lo; st_body_hi = d::k_st_body_hi;
			break;
		case ImagingMode::Standard:
			break;
		}
	}
};