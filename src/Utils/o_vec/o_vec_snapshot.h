#pragma once
// Compatibility shim (removed in phase 6). New code: ui/o_vec_ui_snapshot.h, make_ui_snapshot().
#include "ui/o_vec_ui_snapshot.h"

// Same flat field names as before, so existing tabs compile unchanged.
struct OVecDebugImGuiSnapshot : ovec_debug::OVecStats
{
	const char* name = "";
	ImVec4      color{};
};

// Old behaviour: always a fresh fragmentation scan. Prefer make_ui_snapshot (Cached) per frame.
template <class Obj>
OVecDebugImGuiSnapshot FillSnapshot(const OVecDebug<Obj>& dbg, const char* name, ImVec4 color)
{
	OVecDebugImGuiSnapshot s;
	static_cast<ovec_debug::OVecStats&>(s) = dbg.stats(ovec_debug::StatsDepth::Fresh);
	s.name = name;
	s.color = color;
	return s;
}