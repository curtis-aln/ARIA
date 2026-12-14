#pragma once
#include "rgb.h"

enum class ImagingMode : int 
{ 
	Standard, 
	Darkfield, 
	Fluorescence, 
	PhaseContrast, 
	StainedBrightfield 
};


enum class FluorCube : int 
{ 
	DAPI, 
	FITC, 
	TRITC, 
	Cy5, 
	Multi 
};


enum class StainPreset : int { 
	HE, 
	MethyleneBlue, 
	Gram, 
	Giemsa, 
	Lugol, 
	NeutralRed, 
	Custom 
};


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