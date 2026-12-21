#pragma once
#include <algorithm>
#include <cstdint>

struct Appearance
{
	static constexpr float k_default_window_alpha = 0.54f;

	float window_alpha = k_default_window_alpha;
	float widget_alpha = 1.f;
	bool  link_alpha = true;
	int   font_index = 0;          // Phase 3
	float ui_scale = 1.f;          // Phase 4
	bool  popout_on_top = false;   // Phase 5
	std::uint32_t generation = 1;  // Phase 3/4: bump to rebuild the font atlas

	// Linked: widgets stay fully opaque at the default panel opacity and fade below it.
	[[nodiscard]] float effective_widget_alpha() const
	{
		return link_alpha ? std::min(1.f, window_alpha / k_default_window_alpha) : widget_alpha;
	}
};