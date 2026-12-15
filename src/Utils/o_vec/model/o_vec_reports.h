#pragma once
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace ovec_debug
{
	// Spatial layout of active vs inactive slots
	struct FragmentationReport
	{
		int   hole_count;           // number of inactive gaps between active slots
		int   longest_hole;         // longest contiguous inactive run (slots)
		int   longest_active_run;   // longest contiguous active run (slots)
		int   min_active_index;     // lowest occupied slot index  (-1 if empty)
		int   max_active_index;     // highest occupied slot index (-1 if empty)
		float spread_ratio;         // (max - min + 1) / array_size
		float fragmentation_score;  // holes / active_objs, clamped [0, 1]
	};

	struct ContainerBytes { size_t used = 0, reserved = 0; };  // size vs capacity, in bytes

	struct MemoryReport
	{
		size_t used = 0;       // sum of size()-based bytes over all six containers
		size_t reserved = 0;   // sum of capacity()-based bytes
		size_t wasted = 0;     // free_count * sizeof(Obj)
		ContainerBytes raw_store, indexes, active_bits, free_list, occupied_list, occupied_pos;
	};

	struct IntegrityIssue
	{
		enum class Kind
		{
			ArraySize, BitsetSize, ActiveBitCount,
			FreeListRange, FreeListDuplicate, FreeListActive, FreeListSize, InactiveVsFree,
			OccupiedRange, OccupiedDuplicate, OccupiedInactive, OccupiedPosMismatch,
			OccupiedSize, OccupiedCount, ObjectId
		};
		Kind        kind;
		uint32_t    slot;
		std::string detail;
	};

	struct IntegrityReport
	{
		int array_size = 0;
		std::vector<IntegrityIssue> issues;
		bool ok() const { return issues.empty(); }
		void add(IntegrityIssue::Kind k, uint32_t slot, std::string detail)
		{
			issues.push_back({ k, slot, std::move(detail) });
		}
	};
}