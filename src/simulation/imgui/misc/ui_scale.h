#pragma once
namespace ui
{
	inline float g_scale = 1.f;
	inline float scale() { return g_scale; }
	inline void  set_scale(const float s) { g_scale = s; }
	inline float px(const float v) { return v * g_scale; }
}