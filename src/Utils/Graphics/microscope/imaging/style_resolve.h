#pragma once

#include "../core/imaging_style.h"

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