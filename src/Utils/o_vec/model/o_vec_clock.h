#pragma once
#include <chrono>

namespace ovec_debug
{
	using Clock = std::chrono::steady_clock;
	using TimePoint = Clock::time_point;

	inline double ms_between(const TimePoint& a, const TimePoint& b)
	{
		return std::chrono::duration<double, std::milli>(b - a).count();
	}
}