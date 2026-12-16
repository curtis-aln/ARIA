#pragma once
#include "adapter/o_vec_view.h"
#include "model/o_vec_stats.h"
#include "tracking/o_vec_churn.h"
#include "tracking/o_vec_peaks.h"

namespace ovec_debug
{
	struct StatsInputs
	{
		const OVecView& view;
		const OpCounters& counters;
		const PeakTracker& peaks;
		const ChurnTracker& churn;
		const FragmentationReport& frag;
		const MemoryReport& memory;
		size_t   capture_count;
		double   uptime_ms;
		uint64_t frag_age_ops;
	};

	OVecStats build_stats(const StatsInputs& in);
}