#pragma once

#include "cell_history.h"

// The cost multiplier is a pure function of age (Cell::old_age_cost_mult_at), so only the vitals are recorded.
struct DeathSample
{
	float age;        // cell internal clock, in ticks
	float energy;     // fraction of max, 0..1
	float integrity;  // fraction of max, 0..1
};

// 4096 samples * 8 ticks = ~32k ticks: onset plus the whole decay window at the default settings.
using DeathHistory = SelectedCellHistory<DeathSample, 4096, 8>;