#pragma once

#include <array>
#include <cstdint>
#include <entities/growth/growth.h>
#include "cell_history.h"

struct GrowthSample
{
	float           age;      // cell internal clock, in ticks (exact in float up to ~16.7M)
	float           mass;
	float           ceiling;
	float           rate;     // how much the ceiling rises on the next tick
	growth::Limiter limiter;  // what limited growth on the most recent tick
};

// 4096 samples * 4 ticks = ~16k ticks, a whole growth curve.
class GrowthHistory : public SelectedCellHistory<GrowthSample, 4096, 4>
{
public:
	// How many recorded samples each limiter accounts for, indexed by growth::Limiter.
	[[nodiscard]] std::array<int, static_cast<size_t>(growth::Limiter::Count)> limiter_counts() const
	{
		std::array<int, static_cast<size_t>(growth::Limiter::Count)> counts{};
		for (int k = 0; k < size(); ++k)
			++counts[static_cast<size_t>(at(k).limiter)];
		return counts;
	}
};