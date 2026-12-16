#pragma once
#include <cstddef>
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

	// Cached: reuse the throttled fragmentation scan (O(1)).  Fresh: rescan now (O(n)).
	enum class StatsDepth { Cached, Fresh };

	// Flat, copyable snapshot of every number a UI needs. No ImGui, no references into the debugger.
	struct OVecStats
	{
		// capacity
		int   active = 0;
		int   free_slots = 0;
		int   array_size = 0;
		float fill_ratio = 0.f;
		// memory
		size_t heap_bytes = 0;
		size_t wasted_bytes = 0;
		// fragmentation (from the cached scan unless Fresh was asked for)
		float frag_score = 0.f;
		int   hole_count = 0;
		int   longest_hole = 0;
		int   longest_run = 0;
		int   min_active_index = -1;
		int   max_active_index = -1;
		float spread_ratio = 0.f;
		uint64_t frag_age_ops = 0;   // ops since the fragmentation scan above (0 = fresh)
		// operations (lifetime)
		uint64_t total_emplaces = 0;
		uint64_t total_adds = 0;
		uint64_t total_removes = 0;
		uint64_t failed_adds = 0;
		uint64_t rejected_removes = 0;
		uint64_t resize_grows = 0;
		uint64_t resize_shrinks = 0;
		uint64_t integrity_failures = 0;
		// peaks
		int peak_active = 0;
		int peak_array_size = 0;
		int peak_free_count = 0;
		// churn
		uint64_t total_churn = 0;
		float    avg_churn = 0.f;
		uint32_t most_churned_slot = 0;
		uint32_t most_churned_count = 0;
		// timing
		double ops_per_sec = 0.0;
		double uptime_ms = 0.0;
		// captures taken
		int snapshot_count = 0;
	};
}