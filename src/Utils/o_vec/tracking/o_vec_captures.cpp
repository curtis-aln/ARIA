#include "o_vec_captures.h"
#include <cassert>

namespace ovec_debug
{
	SnapshotDiff CaptureLog::diff(int a, int b) const
	{
		assert(a >= 0 && a < static_cast<int>(items_.size()));
		assert(b >= 0 && b < static_cast<int>(items_.size()));
		const Snapshot& sa = items_[a];
		const Snapshot& sb = items_[b];

		SnapshotDiff d;
		d.from_label = sa.label;
		d.to_label = sb.label;
		d.elapsed_ms = ms_between(sa.timestamp, sb.timestamp);
		d.delta_active = sb.active_count - sa.active_count;
		d.delta_free = sb.free_count - sa.free_count;
		d.delta_array_size = sb.array_size - sa.array_size;
		d.delta_fill_ratio = sb.fill_ratio - sa.fill_ratio;
		d.delta_fragmentation = sb.fragmentation - sa.fragmentation;
		d.delta_emplaces = sb.total_emplaces - sa.total_emplaces;
		d.delta_adds = sb.total_adds - sa.total_adds;
		d.delta_removes = sb.total_removes - sa.total_removes;
		d.delta_failed_adds = sb.failed_adds - sa.failed_adds;
		d.delta_churn = sb.total_churn - sa.total_churn;
		return d;
	}
}