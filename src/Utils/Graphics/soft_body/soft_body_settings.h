#pragma once

#include <algorithm>
#include <cmath>
#include <vector>

#include <SFML/System/Vector2.hpp>
#include <imgui.h>

// Render thread only, like CellLookSettings.
struct SoftBodySettings
{
	inline static bool  enabled = true;
	inline static float px_off = 5.f;          // below this on-screen radius nothing is deformed
	inline static float px_full = 18.f;        // at or above this the full effect applies
	inline static float max_stretch = 0.35f;
	inline static float v_min = 0.02f;         // speed / radius where stretch starts
	inline static float v_ref = 0.30f;         // speed / radius where stretch is maximal (calibrate with the readout)
	inline static float volume_keep = 1.f;     // 1 = area preserving
	inline static float rim_slide_gain = 0.5f; // rim slide while stretch is on (1 = old behaviour)

	inline static float debug_max_ratio = 0.f; // fastest speed / radius seen this frame
	inline static size_t debug_deformed = 0;   // cells with stretch > 0 this frame

	inline static float jelly_gain = 2.5f;       // impulse per velocity change, relative to v_ref (0 = jelly off)
	inline static float jelly_stiffness = 120.f; // spring, 1/s^2
	inline static float jelly_damping = 8.f;     // below 2*sqrt(stiffness) = underdamped, so it overshoots
	inline static float jelly_max = 0.30f;       // max deformation from jelly

	inline static bool   contact_squish = true;
	inline static float  px_mesh = 24.f;        // cells smaller than this on screen never squish
	inline static float  skin = 0.f;
	inline static float  max_squash = 0.35f;    // max flattening as a fraction of radius
	inline static float  bulge = 0.35f;
	inline static float  k_smooth = 0.08f;      // blend width where two flat faces meet
	inline static float  pressure = 0.6f;       // extra brightness / absorb on pressed edges
	inline static int    max_tier2_cells = 1500;
	inline static size_t debug_tier2 = 0;

	inline static float lag_shift = 0.5f;   // how far the interior slides against the membrane, as a fraction of q * radius
	inline static float mass_exp = 1.f;     // 0 = all cells respond alike, 1 = mass proportional to radius squared

	inline static bool  governor = true;
	inline static float budget_ms = 3.0f;   // budget for the whole render_protozoa call (CPU side)
	inline static float quality = 1.f;      // 1 = full; scales the squished-cell cap, drops N to 12, and below 0.05 turns squish off
	inline static float debug_ms = 0.f;     // smoothed render_protozoa time
};

// Symmetric 2x2 matrix applied to sprite offsets from the cell centre. Default = identity.
struct SoftDeform
{
	float xx = 1.f, xy = 0.f, yy = 1.f;
	float ox = 0.f, oy = 0.f;   // interior shift in world units (absorb and body passes only)
};

namespace soft_body_detail
{
	inline float smoothstep(const float a, const float b, const float x)
	{
		const float t = std::clamp((x - a) / std::max(b - a, 1e-6f), 0.f, 1.f);
		return t * t * (3.f - 2.f * t);
	}
}

// Fills out[i] for every cell. Returns false (and the caller should pass nullptr to the batches) if nothing deforms.
inline bool build_stretch(const std::vector<sf::Vector2f>& vel, const std::vector<float>& radii,
	const float zoom, std::vector<SoftDeform>& out)
{
	using S = SoftBodySettings;
	const size_t n = std::min(vel.size(), radii.size());
	out.resize(n);

	float max_ratio = 0.f;
	size_t deformed = 0;
	for (size_t i = 0; i < n; ++i)
	{
		out[i] = {};
		const float r = radii[i];
		const float fade = soft_body_detail::smoothstep(S::px_off, S::px_full, r * zoom);
		if (fade <= 0.f || r <= 0.f)
			continue;

		const float speed = std::hypot(vel[i].x, vel[i].y);
		const float ratio = speed / r;
		max_ratio = std::max(max_ratio, ratio);

		const float s = S::max_stretch * soft_body_detail::smoothstep(S::v_min, S::v_ref, ratio) * fade;
		if (s <= 0.f || speed < 1e-6f)
			continue;

		const float dx = vel[i].x / speed, dy = vel[i].y / speed;
		const float along = 1.f + s;
		const float across = std::pow(along, -S::volume_keep);
		const float k = along - across;
		out[i] = { across + k * dx * dx, k * dx * dy, across + k * dy * dy };
		++deformed;
	}

	S::debug_max_ratio = max_ratio;
	S::debug_deformed = deformed;
	return deformed > 0;
}

// ms = time of the last render_protozoa call. active = squish actually produced fans this frame.
inline void soft_body_govern(const float ms, const bool active)
{
	using S = SoftBodySettings;
	S::debug_ms += (ms - S::debug_ms) * 0.1f;
	if (!S::governor)
	{
		S::quality = 1.f;
		return;
	}
	if (active && S::debug_ms > S::budget_ms)
		S::quality *= 0.97f;                                   // shrink slowly, no popping
	else if (!active || S::debug_ms < 0.7f * S::budget_ms)
		S::quality = std::min(S::quality * 1.02f + 0.002f, 1.f);   // recover with hysteresis
}

// Contact fans. n[i] = 0: plain quad, otherwise a fan with n ring points whose radial scales are f[off[i] .. off[i]+n).
struct SoftRings
{
	std::vector<uint8_t>  n{};
	std::vector<uint32_t> off{};
	std::vector<float>    f{};
	bool any = false;
};

inline const std::vector<sf::Vector2f>& soft_ring_dirs(const int n)
{
	const auto make = [](const int count)
		{
			std::vector<sf::Vector2f> d(static_cast<size_t>(count));
			for (int k = 0; k < count; ++k)
			{
				const float a = 6.2831853f * static_cast<float>(k) / static_cast<float>(count);
				d[static_cast<size_t>(k)] = { std::cos(a), std::sin(a) };
			}
			return d;
		};
	static const std::vector<sf::Vector2f> t12 = make(12), t16 = make(16), t24 = make(24);
	return n == 12 ? t12 : (n == 16 ? t16 : t24);
}

// Call next to draw_cell_look_ui()
inline void draw_soft_body_ui()
{
	using S = SoftBodySettings;
	if (!ImGui::CollapsingHeader("Soft bodies"))
		return;

	ImGui::Checkbox("Enabled##soft", &S::enabled);
	ImGui::SliderFloat("Max stretch", &S::max_stretch, 0.f, 1.f);
	ImGui::SliderFloat("Speed start (v/r)", &S::v_min, 0.f, 2.f);
	ImGui::SliderFloat("Speed full (v/r)", &S::v_ref, 0.001f, 2.f);
	ImGui::SliderFloat("Volume keep", &S::volume_keep, 0.f, 1.f);
	ImGui::SliderFloat("Rim slide gain", &S::rim_slide_gain, 0.f, 1.f);
	ImGui::SliderFloat("Fade start (px)", &S::px_off, 0.f, 40.f);
	ImGui::SliderFloat("Fade full (px)", &S::px_full, 1.f, 80.f);
	ImGui::Text("Fastest v/r: %.4f, stretched: %zu", S::debug_max_ratio, S::debug_deformed);

	ImGui::SliderFloat("Jelly gain", &S::jelly_gain, 0.f, 10.f);
	ImGui::SliderFloat("Jelly stiffness", &S::jelly_stiffness, 10.f, 400.f);
	ImGui::SliderFloat("Jelly damping", &S::jelly_damping, 0.f, 40.f);
	ImGui::SliderFloat("Jelly max", &S::jelly_max, 0.f, 0.6f);

	ImGui::Checkbox("Contact squish", &S::contact_squish);
	ImGui::SliderFloat("Mesh from (px)", &S::px_mesh, 10.f, 80.f);
	ImGui::SliderFloat("Skin", &S::skin, -0.1f, 0.2f);
	ImGui::SliderFloat("Max squash", &S::max_squash, 0.f, 0.6f);
	ImGui::SliderFloat("Bulge", &S::bulge, 0.f, 1.f);
	ImGui::SliderFloat("Corner smooth", &S::k_smooth, 0.f, 0.3f);
	ImGui::SliderFloat("Pressure tint", &S::pressure, 0.f, 2.f);
	ImGui::SliderInt("Max squished cells", &S::max_tier2_cells, 0, 5000);
	ImGui::Text("Squished cells: %zu", S::debug_tier2);

	ImGui::SliderFloat("Interior lag shift", &S::lag_shift, 0.f, 1.f);
	ImGui::SliderFloat("Mass effect", &S::mass_exp, 0.f, 2.f);

	ImGui::Checkbox("Budget governor", &S::governor);
	ImGui::SliderFloat("Budget (ms)", &S::budget_ms, 0.5f, 10.f);
	ImGui::Text("render_protozoa: %.2f ms, quality %.2f", S::debug_ms, S::quality);
}