#pragma once
// The only core-adjacent file that includes ImGui.
#include <imgui.h>
#include "../o_vec_debug.h"

// OVecStats plus display identity (belongs to the UI layer, not the instrumentation).
struct OVecUiSnapshot
{
	const char* name = "";   // e.g. "Cells"
	ImVec4               color{};
	ovec_debug::OVecStats stats;
};

// Cached (default) reuses the throttled fragmentation scan, so this is O(1) per frame.
template <class Obj>
OVecUiSnapshot make_ui_snapshot(const OVecDebug<Obj>& dbg, const char* name, ImVec4 color,
	ovec_debug::StatsDepth depth = ovec_debug::StatsDepth::Cached)
{
	OVecUiSnapshot s;
	s.name = name;
	s.color = color;
	s.stats = dbg.stats(depth);
	return s;
}