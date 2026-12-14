#pragma once

#include "lens_settings.h"
#include "lens_focus.h"

// Owns the focus-pull state and feeds it from LensSettings. Render thread only.
class LensFocus
{
	lens_focus::State  state_{};
	lens_focus::Params params_{};

public:
	// Call once per frame with the camera zoom, even on frames where the world is not drawn, so a pause
	// never turns into one big jump. Returns the depth the lens is focused at: 1 is the world plane
	// (nothing thrown out of focus), larger is in front of it, smaller is behind it.
	float update(const float zoom, const float dt)
	{
		using L = LensSettings;
		params_.dof_width = std::max(L::dof_width, 0.05f);
		params_.settle_seconds = std::max(L::focus_settle_s, 0.01f);
		// With the pull off the kick is zero, so any leftover offset eases back to 0 instead of snapping.
		params_.kick = (L::enabled && L::focus_pull) ? std::max(L::focus_kick, 0.f) : 0.f;

		lens_focus::update(state_, params_, zoom, dt);
		return lens_focus::focus_depth(state_, params_);
	}

	void kick(const float amount)
	{
		if (!std::isfinite(amount))
			return;
		const float limit = std::max(params_.max_offset, 0.f);
		state_.offset = std::clamp(state_.offset + amount, -limit, limit);
	}

	// Blur amount for the whole frame during a focus pull: 0 = sharp, 1 = full world_blur strength.
// Zero when lens effects, depth of field or world blur is off. Can exceed 1 if strength is above 1.
	[[nodiscard]] float world_defocus() const
	{
		using L = LensSettings;
		if (!L::enabled || !L::depth_of_field || !L::world_blur)
			return 0.f;
		return lens_focus::world_defocus(state_, params_) * std::max(L::world_blur_strength, 0.f);
	}
};