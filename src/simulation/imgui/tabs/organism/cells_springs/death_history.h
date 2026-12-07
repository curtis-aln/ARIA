#pragma once

#include <cstdint>
#include <Utils/ring_buffer.h>

// What the Death tab remembers about the selected cell's vitals. Grip efficiency is not stored: it is a pure
// function of age (Cell::grip_efficiency_at), so the plot can draw the whole curve without any history.
// Like GrowthHistory, this only holds samples taken while the cell was selected and restarts on a new selection.
struct DeathSample
{
	float age;        // cell internal clock, in ticks
	float energy;     // fraction of max, 0..1
	float integrity;  // fraction of max, 0..1
};

class DeathHistory : public RingBuffer<DeathSample, 4096>
{
public:
	// 4096 samples * 8 ticks = ~32k ticks, which covers onset + the whole decay window at the default settings.
	static constexpr float sample_interval = 8.f;

	void record(const uint32_t cell_id, const DeathSample& sample)
	{
		if (cell_id != cell_id_ || (!empty() && sample.age < newest().age))
		{
			clear();
			cell_id_ = cell_id;
		}
		if (!empty() && sample.age - newest().age < sample_interval)
			return;
		push(sample);
	}

private:
	uint32_t cell_id_ = 0xFFFFFFFFu;
};