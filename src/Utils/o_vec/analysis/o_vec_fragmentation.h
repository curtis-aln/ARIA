#pragma once
#include "../adapter/o_vec_view.h"

namespace ovec_debug
{
	// O(n) spatial scan of the active bitset.
	FragmentationReport analyze_fragmentation(const OVecView& v);
}