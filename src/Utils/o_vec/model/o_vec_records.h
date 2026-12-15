#pragma once
// Plain-data records moved out of OVecDebug (phase 1).
// Snapshot/SnapshotDiff/Sample/AlertConfig move on to tracking/ in phase 3.
#include <cstdint>
#include <string>
#include "o_vec_clock.h"

namespace ovec_debug
{
	// Complete state captured at one instant
	struct Snapshot
	{
		std::string label;
		TimePoint   timestamp;

		int      active_count;   // vec_.active_objs
		int      free_count;     // vec_.free_count
		int      array_size;     // active_count + free_count
		float    fill_ratio;     // active / array_size
		float    fragmentation;  // 0 = compact, 1 = maximally fragmented

		uint64_t total_emplaces;
		uint64_t total_adds;
		uint64_t total_removes;
		uint64_t failed_adds;
		uint64_t total_churn;
	};

	// Element-wise signed delta between two Snapshots
	struct SnapshotDiff
	{
		std::string from_label;
		std::string to_label;
		double      elapsed_ms;

		int      delta_active;
		int      delta_free;
		int      delta_array_size;
		float    delta_fill_ratio;
		float    delta_fragmentation;

		uint64_t delta_emplaces;
		uint64_t delta_adds;
		uint64_t delta_removes;
		uint64_t delta_failed_adds;
		uint64_t delta_churn;
	};

	// Thresholds that trigger warnings
	struct AlertConfig
	{
		float    max_fill_ratio = 0.95f;
		float    max_fragmentation = 0.50f;
		uint32_t max_slot_churn = 1'000;
		uint32_t frag_check_interval = 256;  // ops between O(n) fragmentation scans (0 = every op)
		bool     print_to_stderr = true;
	};

	// One timestamped history entry
	struct Sample
	{
		TimePoint time;
		int       active;
		int       free_count;
		int       array_size;
	};
}