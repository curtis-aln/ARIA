#pragma once
#include <vector>
#include "../model/o_vec_records.h"

namespace ovec_debug
{
	// Labelled snapshots plus diffing between them.
	class CaptureLog
	{
	public:
		int add(Snapshot s) { items_.push_back(std::move(s)); return static_cast<int>(items_.size()) - 1; }
		void clear() { items_.clear(); }
		void reserve(size_t n) { items_.reserve(n); }
		size_t size() const { return items_.size(); }
		bool empty() const { return items_.empty(); }
		const Snapshot& operator[](int i) const { return items_[i]; }

		// Element-wise signed delta from capture a to capture b.
		SnapshotDiff diff(int a, int b) const;

	private:
		std::vector<Snapshot> items_;
	};
}