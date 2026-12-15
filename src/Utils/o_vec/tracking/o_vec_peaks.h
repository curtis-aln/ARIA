#pragma once
#include "../model/o_vec_clock.h"

namespace ovec_debug
{
	// High-water marks with timestamps. O(1); the clock is read only when a peak changes.
	struct PeakTracker
	{
		int active = 0, array_size = 0, free_count = 0;
		TimePoint active_time, array_size_time, free_time;

		void update(int active_now, int array_now, int free_now)
		{
			if (active_now > active) { active = active_now;       active_time = Clock::now(); }
			if (array_now > array_size) { array_size = array_now;    array_size_time = Clock::now(); }
			if (free_now > free_count) { free_count = free_now;     free_time = Clock::now(); }
		}
	};
}