#pragma once

#include <algorithm>

#include "soft_body_settings.h"

namespace soft_body
{
	// Call once per frame with the CPU time of render_protozoa. Shrinks SoftBodySettings::quality slowly while
	// over budget and recovers it with hysteresis, so the effect never pops.
	inline void update_quality_governor(const float frame_ms, const bool fans_drawn)
	{
		using S = SoftBodySettings;
		SoftBodyStats::smoothed_frame_ms += (frame_ms - SoftBodyStats::smoothed_frame_ms) * 0.1f;

		if (!S::budget_governor_enabled)
		{
			S::quality = 1.f;
			return;
		}
		if (fans_drawn && SoftBodyStats::smoothed_frame_ms > S::frame_budget_ms)
			S::quality *= 0.97f;
		else if (!fans_drawn || SoftBodyStats::smoothed_frame_ms < 0.7f * S::frame_budget_ms)
			S::quality = std::min(S::quality * 1.02f + 0.002f, 1.f);
	}
}