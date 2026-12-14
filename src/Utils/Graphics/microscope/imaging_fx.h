#pragma once

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <initializer_list>
#include <imgui.h>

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

// ── Settings -> the parameter structs of the pure maths (the CPU reference the shader mirrors) ─────────────────────
namespace imaging_fx
{
	// Keeps a band valid for GLSL smoothstep (edge0 < edge1).
	inline void make_band(float& lo, float& hi) { lo = std::clamp(lo, 0.f, 0.98f); hi = std::clamp(hi, lo + 0.01f, 1.f); }

	[[nodiscard]] inline imaging_mode::DarkfieldParams darkfield()
	{
		using S = ImagingSettings;
		imaging_mode::DarkfieldParams p;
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

	[[nodiscard]] inline imaging_mode::PhaseParams phase()
	{
		using S = ImagingSettings;
		imaging_mode::PhaseParams p;
		p.grey = S::ph_grey; p.body_gain = S::ph_body_gain; p.halo_gain = S::ph_halo_gain; p.shade_gain = S::ph_shade_gain;
		p.polarity = S::ph_polarity < 0 ? -1.f : 1.f;
		static constexpr Rgb k_tint[3] = { { 1.f, 1.f, 1.f },{ 0.85f, 1.f, 0.8f },{ 1.f, 0.93f, 0.8f } };
		p.tint = k_tint[std::clamp(S::ph_filter, 0, 2)];
		return p;
	}

	// Phase radii in screen pixels at 1080p (the outer one is kept larger than the inner one).
	[[nodiscard]] inline float phase_r_in() { return std::max(ImagingSettings::ph_r_in_px, 0.5f); }
	[[nodiscard]] inline float phase_r_out() { return std::max(ImagingSettings::ph_r_out_px, phase_r_in() + 0.5f); }

	[[nodiscard]] inline imaging_mode::Dye dye_custom()
	{
		using S = ImagingSettings;
		return { "Custom",{ S::st_custom_a[0], S::st_custom_a[1], S::st_custom_a[2] },{ S::st_custom_b[0], S::st_custom_b[1], S::st_custom_b[2] } };
	}

	[[nodiscard]] inline imaging_mode::Dye dye()
	{
		using S = ImagingSettings;
		if (static_cast<StainPreset>(S::st_dye) == StainPreset::Custom)
			return dye_custom();
		return imaging_mode::dye_of(static_cast<StainPreset>(S::st_dye));
	}

	[[nodiscard]] inline imaging_mode::StainParams stain()
	{
		using S = ImagingSettings;
		imaging_mode::StainParams p = imaging_mode::make_stain_params(dye());
		p.strength = S::st_strength; p.vibrance = S::st_vibrance; p.edge_dark = S::st_edge_dark;
		p.core_lo = S::st_core_lo; p.core_hi = S::st_core_hi; p.body_lo = S::st_body_lo; p.body_hi = S::st_body_hi;
		make_band(p.core_lo, p.core_hi);
		make_band(p.body_lo, p.body_hi);
		p.body_hi = std::min(p.body_hi, p.core_hi);
		p.body_lo = std::min(p.body_lo, p.body_hi - 0.01f);
		return p;
	}
}

// Owns the time-varying imaging state (turret transition, photobleaching, stain-in) and resolves the per-frame
// ImagingStyle that Simulation, PostFx and DepthBackdrop read. Render thread only.
//
// The mode the user picked lives in ImagingSettings::mode (the UI writes it directly). Each update() the controller
// notices a change and runs the turret transition: the focus is kicked out at once (Simulation feeds consume_focus_kick()
// to LensFocus::kick, so the world racks out of focus), the effective mode flips halfway through while the picture is
// blurred, then the focus settles back into the new mode.
class ImagingController
{
	ImagingMode shown_ = ImagingSettings::mode;    // the mode actually rendered this frame
	ImagingMode target_ = ImagingSettings::mode;   // the mode the user asked for
	bool  transitioning_ = false;
	bool  flipped_ = false;
	bool  kick_pending_ = false;
	float transition_t_ = 0.f;

	float exposure_s_ = 0.f;   // fluorescence exposure so far (photobleaching)
	float clock_ = 0.f;        // for the lamp flicker

	float stain_t_ = 0.f;      // 0..stain_in_s + lag; dye A follows it, dye B follows it delayed
	bool  staining_ = false;

	static constexpr float k_max_dt = 0.1f;

	void start_transition()
	{
		transitioning_ = true;
		flipped_ = false;
		kick_pending_ = true;
		transition_t_ = 0.f;
	}

	void on_enter(const ImagingMode m)
	{
		// Entering stained brightfield drops the dye onto the slide: the colour blooms in from unstained.
		if (m == ImagingMode::StainedBrightfield)
			apply_dye();
	}

	[[nodiscard]] static float stain_progress(const float t, const float length)
	{
		return imaging_mode::smoothstep(0.f, std::max(length, 0.05f), t);
	}

public:
	// Starts a mode change (also writes ImagingSettings::mode so the UI follows, e.g. when the cycle key calls this).
	void request_mode(const ImagingMode m)
	{
		ImagingSettings::mode = m;
		if (m == target_)
			return;
		target_ = m;
		// Retargeting before the flip just changes where the flip lands; after it, a fresh turret click is needed.
		if (!transitioning_ || flipped_)
			start_transition();
	}

	// Cycle key: steps through the five modes, wrapping.
	void cycle(const int step = 1)
	{
		constexpr int n = 5;
		const int next = ((static_cast<int>(target_) + step) % n + n) % n;
		request_mode(static_cast<ImagingMode>(next));
	}

	void restain() { exposure_s_ = 0.f; }   // fluorescence: a fresh sample

	void apply_dye() { stain_t_ = 0.f; staining_ = true; }
	void wash() { staining_ = false; }

	// One-shot: the amount LensFocus::kick should be given this frame (0 almost always).
	[[nodiscard]] float consume_focus_kick()
	{
		if (!kick_pending_)
			return 0.f;
		kick_pending_ = false;
		return imaging_defaults::k_turret_kick;
	}

	[[nodiscard]] ImagingMode shown_mode() const { return shown_; }
	[[nodiscard]] bool in_transition() const { return transitioning_; }

	// Call once per frame, even when the world is not drawn (like LensFocus::update).
	[[nodiscard]] ImagingStyle update(float dt)
	{
		using S = ImagingSettings;
		namespace d = imaging_defaults;

		if (!(dt >= 0.f))
			dt = 0.f;
		dt = std::min(dt, k_max_dt);
		clock_ += dt;

		// One-shot requests from the UI.
		if (S::restain_requested) { restain(); S::restain_requested = false; }
		if (S::apply_dye_requested) { apply_dye(); S::apply_dye_requested = false; }
		if (S::wash_requested) { wash(); S::wash_requested = false; }

		// The combo in the UI writes S::mode directly.
		if (S::mode != target_)
			request_mode(S::mode);

		// Turret transition: the effective mode flips at the middle, while the picture is blurred.
		if (transitioning_)
		{
			transition_t_ += dt;
			if (!flipped_ && transition_t_ >= 0.5f * d::k_turret_s)
			{
				shown_ = target_;
				flipped_ = true;
				on_enter(shown_);
			}
			if (transition_t_ >= d::k_turret_s)
				transitioning_ = false;
		}

		// Photobleaching: the sample fades while it is being exposed, and slowly recovers while another mode is on.
		if (shown_ == ImagingMode::Fluorescence)
			exposure_s_ += dt;
		else
			exposure_s_ = std::max(exposure_s_ - dt * d::k_rest_recovery, 0.f);

		const float floor_v = std::clamp(S::fl_bleach_floor, 0.f, 1.f);
		float bleach = imaging_mode::bleach_factor(exposure_s_, S::fl_bleach_tau_s, floor_v);
		S::exposure_display = floor_v < 0.999f ? std::clamp((1.f - bleach) / (1.f - floor_v), 0.f, 1.f) : 0.f;

		// Arc-lamp flicker: two incommensurate sines, so it never visibly repeats.
		const float flicker = 0.5f * (std::sin(clock_ * 17.3f) + std::sin(clock_ * 7.1f + 1.3f));
		bleach *= 1.f + std::max(S::fl_flicker, 0.f) * flicker;

		// Stain-in: dye A first, dye B about 0.4 s behind. Wash runs it backwards, a little faster.
		const float in_s = std::max(S::st_stain_in_s, 0.05f);
		const float t_max = in_s + d::k_counterstain_lag_s;
		stain_t_ = std::clamp(stain_t_ + (staining_ ? dt : -1.5f * dt), 0.f, t_max);

		ImagingStyle style = imaging_mode::resolve_style(shown_, static_cast<FluorCube>(std::clamp(S::fl_cube, 0, 4)),
			static_cast<StainPreset>(std::clamp(S::st_dye, 0, 6)));
		style.bleach = std::clamp(bleach, 0.f, 1.25f);
		style.stain_a = stain_progress(stain_t_, in_s);
		style.stain_b = stain_progress(stain_t_ - d::k_counterstain_lag_s, in_s);
		return style;
	}
};

// ── UI ──────────────────────────────────────────────────────────────────────────────────────────────────────────
// Call from inside any tab's draw(), next to draw_lens_ui().
inline void draw_imaging_ui()
{
	using S = ImagingSettings;
	namespace d = imaging_defaults;

	const auto tip = [](const char* text)
		{
			if (ImGui::IsItemHovered())
				ImGui::SetTooltip("%s", text);
		};

	const auto to_im = [](const Rgb c) { return ImVec4(c.r, c.g, c.b, 1.f); };

	// A row of little colour chips showing what the active mode maps the image to.
	const auto strip = [&](const char* id, std::initializer_list<Rgb> colours)
		{
			constexpr ImGuiColorEditFlags flags = ImGuiColorEditFlags_NoTooltip | ImGuiColorEditFlags_NoAlpha | ImGuiColorEditFlags_NoPicker;
			ImGui::PushID(id);
			int i = 0;
			for (const Rgb c : colours)
			{
				if (i++ > 0)
					ImGui::SameLine(0.f, 2.f);
				ImGui::PushID(i);
				ImGui::ColorButton("##chip", to_im(c), flags, ImVec2(26.f, 14.f));
				ImGui::PopID();
			}
			ImGui::PopID();
		};

	ImGui::SeparatorText("Imaging");

	int m = static_cast<int>(S::mode);
	if (ImGui::Combo("Contrast method", &m, "Standard\0Darkfield\0Fluorescence\0Phase contrast\0Stained brightfield\0"))
		S::mode = static_cast<ImagingMode>(m);
	tip("How the specimen is lit and imaged. Changing it racks the focus out for a moment, like a turret click.");

	if (S::mode == ImagingMode::Standard)
		return;

	ImGui::PushID(m);

	switch (S::mode)
	{
	case ImagingMode::Darkfield:
	{
		const auto p = imaging_fx::darkfield();
		strip("df", { p.c0, p.c1, p.c2 });
		ImGui::SliderFloat("Edge brightness", &S::df_rim_gain, 0.f, 5.f, "%.2f");
		tip("How much brighter than its surroundings a pixel must be to count as lit from the side.");
		ImGui::SliderFloat("Interior level", &S::df_body_gain, 0.f, 1.f, "%.2f");
		ImGui::SliderFloat("Glow", &S::df_glow_gain, 0.f, 1.f, "%.2f");
		ImGui::SliderFloat("Edge width (px)", &S::df_edge_px, 0.5f, 8.f, "%.1f");
		ImGui::SliderFloat("Keep original colour", &S::df_hue_keep, 0.f, 1.f, "%.2f");
		break;
	}
	case ImagingMode::Fluorescence:
	{
		ImGui::Combo("Filter cube", &S::fl_cube, "DAPI (blue)\0FITC (green)\0TRITC (red)\0Cy5 (magenta)\0Multi-colour\0");
		const auto p = imaging_fx::fluorescence();
		strip("fl", p.multichannel ? std::initializer_list<Rgb>{ p.emit[0], p.emit[1], p.emit[2] } : std::initializer_list<Rgb>{ p.emit[0] });
		ImGui::SliderFloat("Gain", &S::fl_gain, 0.2f, 4.f, "%.2f");
		ImGui::SliderFloat("Contrast curve", &S::fl_gamma, 0.4f, 1.6f, "%.2f");
		tip("Below 1 lifts dim structures, above 1 keeps only the brightest.");
		ImGui::SliderFloat("Shot noise", &S::fl_noise, 0.f, 0.4f, "%.2f");
		ImGui::SliderFloat("Lamp flicker", &S::fl_flicker, 0.f, 0.15f, "%.3f");
		ImGui::SliderFloat("Bleach time (s)", &S::fl_bleach_tau_s, 0.f, 300.f, "%.0f");
		tip("Time constant of photobleaching. 0 turns bleaching off.");
		ImGui::SliderFloat("Bleach floor", &S::fl_bleach_floor, 0.f, 1.f, "%.2f");
		ImGui::ProgressBar(S::exposure_display, ImVec2(-FLT_MIN, 0.f), "exposure");
		if (ImGui::Button("Re-stain sample"))
			S::restain_requested = true;
		tip("Fresh fluorophores: undoes the photobleaching.");
		break;
	}
	case ImagingMode::PhaseContrast:
	{
		const auto p = imaging_fx::phase();
		strip("ph", { { p.grey * p.tint.r, p.grey * p.tint.g, p.grey * p.tint.b }, p.tint });
		ImGui::SliderFloat("Background grey", &S::ph_grey, 0.2f, 0.8f, "%.2f");
		ImGui::SliderFloat("Body darkness", &S::ph_body_gain, 0.f, 2.f, "%.2f");
		ImGui::SliderFloat("Halo", &S::ph_halo_gain, 0.f, 4.f, "%.2f");
		tip("The bright ring around every edge, the signature of phase contrast.");
		ImGui::SliderFloat("Shade-off", &S::ph_shade_gain, 0.f, 2.f, "%.2f");
		ImGui::SliderFloat("Halo inner radius (px)", &S::ph_r_in_px, 0.5f, 10.f, "%.1f");
		ImGui::SliderFloat("Halo outer radius (px)", &S::ph_r_out_px, 1.f, 24.f, "%.1f");
		int pol = S::ph_polarity < 0 ? 1 : 0;
		if (ImGui::Combo("Polarity", &pol, "Positive (dark bodies)\0Negative (bright bodies)\0"))
			S::ph_polarity = pol ? -1 : 1;
		ImGui::Combo("Filter", &S::ph_filter, "None\0Green\0Warm\0");
		break;
	}
	case ImagingMode::StainedBrightfield:
	{
		// Dye cabinet: one bottle per preset, dye A and dye B side by side. Clicking a bottle drops that dye on the slide.
		constexpr ImGuiColorEditFlags flags = ImGuiColorEditFlags_NoTooltip | ImGuiColorEditFlags_NoAlpha | ImGuiColorEditFlags_NoPicker;
		constexpr int n_bottles = 7;   // six presets + Custom
		for (int i = 0; i < n_bottles; ++i)
		{
			const bool custom = i == static_cast<int>(StainPreset::Custom);
			const imaging_mode::Dye dye = custom ? imaging_fx::dye_custom() : imaging_mode::dye_of(static_cast<StainPreset>(i));
			if (i % 4 != 0)
				ImGui::SameLine(0.f, 10.f);

			ImGui::PushID(i);
			ImGui::BeginGroup();
			const bool a = ImGui::ColorButton("##a", to_im(dye.a), flags, ImVec2(20.f, 30.f));
			const ImVec2 lo = ImGui::GetItemRectMin();
			ImGui::SameLine(0.f, 0.f);
			const bool b = ImGui::ColorButton("##b", to_im(dye.b), flags, ImVec2(20.f, 30.f));
			const ImVec2 hi = ImGui::GetItemRectMax();
			ImGui::EndGroup();
			if (S::st_dye == i)
				ImGui::GetWindowDrawList()->AddRect(ImVec2(lo.x - 2.f, lo.y - 2.f), ImVec2(hi.x + 2.f, hi.y + 2.f), IM_COL32(255, 255, 255, 220), 3.f, 0, 2.f);
			if (a || b)
			{
				S::st_dye = i;
				S::apply_dye_requested = true;
			}
			if (ImGui::IsItemHovered())
				ImGui::SetTooltip("%s", dye.name);
			ImGui::PopID();
		}

		if (S::st_dye == static_cast<int>(StainPreset::Custom))
		{
			ImGui::ColorEdit3("Dye A (cores)", S::st_custom_a, ImGuiColorEditFlags_NoInputs);
			ImGui::ColorEdit3("Dye B (bodies)", S::st_custom_b, ImGuiColorEditFlags_NoInputs);
			tip("Colours are what the dye lets through at full density.");
		}

		if (ImGui::Button("Apply dye"))
			S::apply_dye_requested = true;
		ImGui::SameLine();
		if (ImGui::Button("Wash"))
			S::wash_requested = true;
		tip("Wash returns the slide to unstained.");

		ImGui::SliderFloat("Stain strength", &S::st_strength, 0.f, 3.f, "%.2f");
		ImGui::SliderFloat("Vibrance", &S::st_vibrance, 0.5f, 2.f, "%.2f");
		ImGui::SliderFloat("Membrane outline", &S::st_edge_dark, 0.f, 2.f, "%.2f");
		ImGui::SliderFloat("Outline width (px)", &S::st_edge_px, 0.5f, 6.f, "%.1f");
		ImGui::SliderFloat("Stain-in time (s)", &S::st_stain_in_s, 0.2f, 8.f, "%.1f");
		if (ImGui::TreeNode("Brightness bands"))
		{
			ImGui::SliderFloat("Cores from", &S::st_core_lo, 0.f, 1.f, "%.2f");
			ImGui::SliderFloat("Cores to", &S::st_core_hi, 0.f, 1.f, "%.2f");
			ImGui::SliderFloat("Bodies from", &S::st_body_lo, 0.f, 1.f, "%.2f");
			ImGui::SliderFloat("Bodies to", &S::st_body_hi, 0.f, 1.f, "%.2f");
			tip("Which scene brightness takes dye A (bright cores) and dye B (dimmer bodies).");
			ImGui::TreePop();
		}
		break;
	}
	case ImagingMode::Standard:
		break;
	}

	if (ImGui::Button("Reset this mode"))
		S::reset_mode(S::mode);

	ImGui::PopID();
}