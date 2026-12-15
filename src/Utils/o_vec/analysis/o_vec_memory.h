#pragma once
#include "../adapter/o_vec_view.h"

namespace ovec_debug
{
	// Covers all six o_vector containers. `used` is size-based (deterministic),
	// `reserved` is capacity-based (implementation-defined).
	MemoryReport estimate_memory(const OVecView& v);
}