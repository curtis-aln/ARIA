#pragma once

#include <string>

namespace post_fx_detail
{
	// Number of blur taps. The imaging GLSL hard-codes 12 in ring_luma(), so keep these in step.
	inline constexpr int k_taps = 12;

	// GLSL sources, defined in post_fx_shaders.cpp.
	extern const std::string k_common;     // uniforms + vignette / illumination, shared by both shaders
	extern const std::string k_imaging;    // imaging modes; must be placed after tex / taps / hash12 / fetch
	extern const std::string k_dof_frag;   // DoF + CA + imaging + vignette + lighting + grain
	extern const std::string k_vig_frag;   // vignette + lighting only (multiply-blended pass)

	extern const std::string k_img_frag;   // imaging only, for the flat plate texture
}