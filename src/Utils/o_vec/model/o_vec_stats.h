#pragma once
#include <cstdint>

namespace ovec_debug
{
	// Lifetime operation counts. Plain data, owned by the facade.
	struct OpCounters
	{
		uint64_t emplaces = 0;
		uint64_t adds = 0;
		uint64_t removes = 0;           // accepted removes only
		uint64_t failed_adds = 0;       // add() returned nullptr
		uint64_t rejected_removes = 0;  // remove() of an inactive / out-of-range slot
		uint64_t resize_grows = 0;
		uint64_t resize_shrinks = 0;
		uint64_t integrity_failures = 0;

		uint64_t total_ops() const { return emplaces + adds + removes; }
	};
}