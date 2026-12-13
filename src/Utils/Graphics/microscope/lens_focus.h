#pragma once

// Pure maths for depth of field and focus pull. No SFML, so it can be tested with plain g++.
// Depth is a pan-speed ratio (multiplicative), so everything here is compared in log space.

#include <algorithm>
#include <cmath>

namespace lens_focus
{
	struct Params
	{
		float focus_depth_world = 1.f;  // the depth of the world plane
		float kick = 0.6f;              // how strongly a change in log(zoom) throws the focus off
		float settle_seconds = 0.35f;   // time constant of the exponential return to focus
		float max_offset = 0.8f;        // clamp of the log-depth offset
		float dof_width = 1.0f;         // log-depth distance at which a layer is fully out of focus
	};

	struct State
	{
		float offset = 0.f;
		double last_log_zoom = 0.0;
		bool primed = false;
	};

	inline constexpr float k_max_dt = 0.1f;

	// Advances the focus pull. Zooming in or out shoves `offset`; it then decays back to 0.
	// Zooming in pushes the focus plane in front of the world (offset > 0), zooming out behind it.
	inline void update(State& s, const Params& p, double zoom, float dt)
	{
		if (!std::isfinite(zoom) || zoom <= 0.0)
			return;

		const double log_zoom = std::log(zoom);
		if (!s.primed)
		{
			// First sample only records the baseline, otherwise the focus would jump at startup.
			s.last_log_zoom = log_zoom;
			s.primed = true;
			return;
		}

		// std::clamp with NaN is undefined-ish, so reject NaN explicitly.
		if (!(dt >= 0.f))
			dt = 0.f;
		dt = std::min(dt, k_max_dt);

		const double delta = log_zoom - s.last_log_zoom;
		s.last_log_zoom = log_zoom;

		// Kick first, then decay: a one-frame jump with dt = 0 still registers.
		s.offset += static_cast<float>(delta) * p.kick;

		if (p.settle_seconds > 1e-6f)
			s.offset *= std::exp(-dt / p.settle_seconds);
		else
			s.offset = 0.f;

		const float limit = std::max(p.max_offset, 0.f);
		s.offset = std::clamp(s.offset, -limit, limit);
		if (!std::isfinite(s.offset))
			s.offset = 0.f;
	}

	// Depth the lens is currently focused at: world depth * exp(offset).
	[[nodiscard]] inline float focus_depth(const State& s, const Params& p)
	{
		return p.focus_depth_world * std::exp(s.offset);
	}

	// Circle of confusion in [0, 1] for something at `layer_depth`: 0 = sharp, 1 = fully defocused.
	// Uses |ln(layer_depth) - ln(focus_depth)| / dof_width, because depth is a pan-speed ratio (multiplicative).
	[[nodiscard]] inline float coc(float layer_depth, float focus_depth, float dof_width)
	{
		if (!(layer_depth > 0.f) || !(focus_depth > 0.f) || !std::isfinite(layer_depth) || !std::isfinite(focus_depth))
			return 0.f;
		const float d = std::fabs(std::log(layer_depth) - std::log(focus_depth));
		if (!(dof_width > 1e-6f))
			return d > 1e-6f ? 1.f : 0.f;
		return std::clamp(d / dof_width, 0.f, 1.f);
	}

	// How far out of focus the world plane itself is, in [0, 1]. Drives the optional screen-space blur (Phase 5).
	[[nodiscard]] inline float world_defocus(const State& s, const Params& p)
	{
		return coc(p.focus_depth_world, focus_depth(s, p), p.dof_width);
	}
}