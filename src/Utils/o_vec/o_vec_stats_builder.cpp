#include "o_vec_stats_builder.h"

namespace ovec_debug
{
	namespace
	{
		void fill_capacity(OVecStats& s, const StatsInputs& in)
		{
			s.active = in.view.active_objs;
			s.free_slots = in.view.free_count;
			s.array_size = s.active + s.free_slots;
			s.fill_ratio = s.array_size == 0 ? 0.f : static_cast<float>(s.active) / s.array_size;
			s.heap_bytes = in.memory.used;
			s.wasted_bytes = in.memory.wasted;
		}

		void fill_fragmentation(OVecStats& s, const StatsInputs& in)
		{
			const FragmentationReport& f = in.frag;
			s.frag_score = f.fragmentation_score;
			s.hole_count = f.hole_count;
			s.longest_hole = f.longest_hole;
			s.longest_run = f.longest_active_run;
			s.min_active_index = f.min_active_index;
			s.max_active_index = f.max_active_index;
			s.spread_ratio = f.spread_ratio;
			s.frag_age_ops = in.frag_age_ops;
		}

		void fill_counters(OVecStats& s, const StatsInputs& in)
		{
			const OpCounters& c = in.counters;
			s.total_emplaces = c.emplaces;
			s.total_adds = c.adds;
			s.total_removes = c.removes;
			s.failed_adds = c.failed_adds;
			s.rejected_removes = c.rejected_removes;
			s.resize_grows = c.resize_grows;
			s.resize_shrinks = c.resize_shrinks;
			s.integrity_failures = c.integrity_failures;
		}

		void fill_peaks_and_churn(OVecStats& s, const StatsInputs& in)
		{
			s.peak_active = in.peaks.active;
			s.peak_array_size = in.peaks.array_size;
			s.peak_free_count = in.peaks.free_count;
			s.total_churn = in.churn.total();
			s.avg_churn = in.view.array_size == 0 ? 0.f
				: static_cast<float>(in.churn.total()) / static_cast<float>(in.view.array_size);
			s.most_churned_slot = in.churn.hottest_slot();
			s.most_churned_count = in.churn.count_at(s.most_churned_slot);
		}

		void fill_timing(OVecStats& s, const StatsInputs& in)
		{
			s.uptime_ms = in.uptime_ms;
			const double sec = in.uptime_ms / 1000.0;
			s.ops_per_sec = sec < 1e-6 ? 0.0 : static_cast<double>(in.counters.total_ops()) / sec;
			s.snapshot_count = static_cast<int>(in.capture_count);
		}
	}

	OVecStats build_stats(const StatsInputs& in)
	{
		OVecStats s;
		fill_capacity(s, in);
		fill_fragmentation(s, in);
		fill_counters(s, in);
		fill_peaks_and_churn(s, in);
		fill_timing(s, in);
		return s;
	}
}