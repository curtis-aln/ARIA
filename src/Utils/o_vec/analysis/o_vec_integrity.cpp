#include "o_vec_integrity.h"

namespace ovec_debug
{
	namespace
	{
		using K = IntegrityIssue::Kind;
		std::string S(long long v) { return std::to_string(v); }

		void check_array_size(const OVecView& v, IntegrityReport& r)
		{
			const int sum = v.active_objs + v.free_count;
			if (v.array_size != sum)
				r.add(K::ArraySize, 0, "array_size=" + S(v.array_size) +
					" != active_objs+free_count=" + S(sum));
			if (v.active && static_cast<int>(v.active->size()) != v.array_size)
				r.add(K::BitsetSize, 0, "active_.size()=" + S(v.active->size()) +
					" != array_size=" + S(v.array_size));
		}

		void check_active_bit_count(const OVecView& v, IntegrityReport& r)
		{
			int bits = 0;
			for (int i = 0, n = v.scannable(); i < n; ++i)
				if ((*v.active)[i]) ++bits;
			if (bits != v.active_objs)
				r.add(K::ActiveBitCount, 0, "active_[] bit count=" + S(bits) +
					" != active_objs=" + S(v.active_objs));
		}

		void check_free_list(const OVecView& v, IntegrityReport& r)
		{
			const int n = v.scannable();
			if (static_cast<int>(v.free_slots.size()) != v.free_count)
				r.add(K::FreeListSize, 0, "free_count=" + S(v.free_count) +
					" exceeds free_list size=" + S(v.free_slots.size()));

			std::vector<bool> seen(n, false);
			for (size_t i = 0; i < v.free_slots.size(); ++i)
			{
				const uint32_t idx = v.free_slots[i];
				if (static_cast<int>(idx) >= n)
				{
					r.add(K::FreeListRange, idx, "free_list[" + S(i) + "]=" + S(idx) +
						" out of range (array_size=" + S(n) + ")");
					continue;
				}
				if (seen[idx]) r.add(K::FreeListDuplicate, idx, "Duplicate in free_list: slot " + S(idx));
				seen[idx] = true;
				if ((*v.active)[idx])
					r.add(K::FreeListActive, idx, "Slot " + S(idx) +
						" is in free_list but active_[" + S(idx) + "]=true");
			}
		}

		void check_inactive_equals_free(const OVecView& v, IntegrityReport& r)
		{
			int inactive = 0;
			for (int i = 0, n = v.scannable(); i < n; ++i)
				if (!(*v.active)[i]) ++inactive;
			if (inactive != v.free_count)
				r.add(K::InactiveVsFree, 0, "Inactive slot count=" + S(inactive) +
					" != free_count=" + S(v.free_count));
		}

		void check_occupied_count(const OVecView& v, IntegrityReport& r)
		{
			if (v.occupied_count != v.active_objs)
				r.add(K::OccupiedCount, 0, "occupied_count=" + S(v.occupied_count) +
					" != active_objs=" + S(v.active_objs));
			if (static_cast<int>(v.occupied_slots.size()) != v.occupied_count)
				r.add(K::OccupiedSize, 0, "occupied_count=" + S(v.occupied_count) +
					" exceeds occupied_list size=" + S(v.occupied_slots.size()));
		}

		void check_occupied_list(const OVecView& v, IntegrityReport& r)
		{
			const int n = v.scannable();
			std::vector<bool> seen(n, false);
			for (size_t i = 0; i < v.occupied_slots.size(); ++i)
			{
				const uint32_t slot = v.occupied_slots[i];
				if (static_cast<int>(slot) >= n)
				{
					r.add(K::OccupiedRange, slot, "occupied_list[" + S(i) + "]=" + S(slot) +
						" out of range (array_size=" + S(n) + ")");
					continue;
				}
				if (seen[slot]) r.add(K::OccupiedDuplicate, slot, "Duplicate in occupied_list: slot " + S(slot));
				seen[slot] = true;
				if (!(*v.active)[slot])
					r.add(K::OccupiedInactive, slot, "Slot " + S(slot) +
						" is in occupied_list but active_[" + S(slot) + "]=false");
				if (slot >= v.occupied_pos.size() || v.occupied_pos[slot] != static_cast<int>(i))
					r.add(K::OccupiedPosMismatch, slot, "occupied_pos[" + S(slot) +
						"] does not point back to occupied_list index " + S(i));
			}
		}
	}

	IntegrityReport check_integrity(const OVecView& v)
	{
		IntegrityReport r;
		r.array_size = v.array_size;
		check_array_size(v, r);
		check_active_bit_count(v, r);
		check_free_list(v, r);
		check_inactive_equals_free(v, r);
		check_occupied_count(v, r);
		check_occupied_list(v, r);
		return r;
	}
}