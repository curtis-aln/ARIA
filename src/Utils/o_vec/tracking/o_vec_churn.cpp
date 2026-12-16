#pragma once

#include <cstdint>
#include <utility>
#include <vector>

namespace ovec_debug
{
	// Per-slot reuse counts. Total and hottest slot are kept incrementally, so every query is O(1).
	// Ties for hottest resolve to the lowest slot index.
	class ChurnTracker
	{
	public:
		void reserve(size_t n) { counts_.reserve(n); }
		void clear() { counts_.clear(); total_ = 0; hot_slot_ = 0; hot_count_ = 0; }

		void ensure(uint32_t slot) { if (slot >= counts_.size()) counts_.resize(slot + 1, 0u); }

		// Returns the slot's new reuse count.
		uint32_t record_reuse(uint32_t slot)
		{
			ensure(slot);
			const uint32_t c = ++counts_[slot];
			++total_;
			if (c > hot_count_ || (c == hot_count_ && slot < hot_slot_)) { hot_count_ = c; hot_slot_ = slot; }
			return c;
		}

		uint32_t count_at(uint32_t slot) const { return slot < counts_.size() ? counts_[slot] : 0u; }
		uint64_t total() const { return total_; }
		uint32_t hottest_slot() const { return hot_slot_; }
		uint32_t hottest_count() const { return hot_count_; }
		size_t   tracked_slots() const { return counts_.size(); }

		// Up to n (slot, count) pairs with count > 0, by count descending then slot ascending. O(slots).
		std::vector<std::pair<uint32_t, uint32_t>> top(size_t n) const;

	private:
		std::vector<uint32_t> counts_;
		uint64_t total_ = 0;
		uint32_t hot_slot_ = 0, hot_count_ = 0;
	};
}