#include "o_vec_fragmentation.h"

namespace ovec_debug
{
	namespace
	{
		// Holes, runs, min and max in one pass.
		FragmentationReport scan_runs(const std::vector<bool>& bits, int n)
		{
			FragmentationReport r{};
			r.min_active_index = -1;
			r.max_active_index = -1;
			int cur_hole = 0, cur_run = 0;

			for (int i = 0; i < n; ++i)
			{
				if (bits[i])
				{
					if (cur_hole > 0)
					{
						++r.hole_count;
						r.longest_hole = std::max(r.longest_hole, cur_hole);
						cur_hole = 0;
					}
					++cur_run;
					r.longest_active_run = std::max(r.longest_active_run, cur_run);
					if (r.min_active_index == -1) r.min_active_index = i;
					r.max_active_index = i;
				}
				else
				{
					cur_run = 0;
					++cur_hole;
				}
			}
			// Inactive tail (slots past the last active object)
			if (cur_hole > 0 && cur_run == 0)
			{
				++r.hole_count;
				r.longest_hole = std::max(r.longest_hole, cur_hole);
			}
			return r;
		}

		void finish(FragmentationReport& r, int n, int active_objs)
		{
			if (r.min_active_index < 0) return;
			r.spread_ratio = static_cast<float>(r.max_active_index - r.min_active_index + 1) / n;
			// More holes than active objects approaches maximum fragmentation
			r.fragmentation_score = std::min(1.0f,
				static_cast<float>(r.hole_count) / std::max(1, active_objs));
		}
	}

	FragmentationReport analyze_fragmentation(const OVecView& v)
	{
		const int n = v.scannable();
		if (n == 0 || v.active_objs == 0)
		{
			FragmentationReport empty{};
			empty.min_active_index = -1;
			empty.max_active_index = -1;
			return empty;
		}
		FragmentationReport r = scan_runs(*v.active, n);
		finish(r, n, v.active_objs);
		return r;
	}
}