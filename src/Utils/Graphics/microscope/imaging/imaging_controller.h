#pragma once

#include "imaging_settings.h"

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
		return smoothstep(0.f, std::max(length, 0.05f), t);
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

		ImagingStyle style = resolve_style(shown_, static_cast<FluorCube>(std::clamp(S::fl_cube, 0, 4)),
			static_cast<StainPreset>(std::clamp(S::st_dye, 0, 6)));
		style.bleach = std::clamp(bleach, 0.f, 1.25f);
		style.stain_a = stain_progress(stain_t_, in_s);
		style.stain_b = stain_progress(stain_t_ - d::k_counterstain_lag_s, in_s);
		return style;
	}
};
