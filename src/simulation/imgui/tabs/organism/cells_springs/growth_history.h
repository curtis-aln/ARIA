#pragma once

#include <cstdint>
#include <entities/growth/growth.h>
#include <Utils/ring_buffer.h>

// What the Growth tab remembers about the selected cell. Any cell can be selected at any moment, so this
// only ever holds samples taken while that cell was selected, and starts over when the selection changes.
struct GrowthSample
{
	float           age;      // cell internal clock, in ticks (exact in float up to ~16.7M)
	float           mass;
	float           ceiling;
	float           rate;     // how much the ceiling rises on the next tick
	growth::Limiter limiter;  // what limited growth on the most recent tick
};

class GrowthHistory : public RingBuffer<GrowthSample, 4096>
{
public:
	// One sample per this many ticks, so the buffer spans ~16k ticks (a whole growth curve) instead of ~70 s of frames.
	static constexpr float sample_interval = 4.f;

	// Call every frame with the selected cell. Starts over when a different cell is selected or its clock
	// runs backwards (pool slot recycled); skips frames where the sim has not advanced far enough.
	void record(const uint32_t cell_id, const GrowthSample& sample)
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

	// How many recorded samples each limiter accounts for, indexed by growth::Limiter.
	[[nodiscard]] std::array<int, static_cast<size_t>(growth::Limiter::Count)> limiter_counts() const
	{
		std::array<int, static_cast<size_t>(growth::Limiter::Count)> counts{};
		for (int k = 0; k < size(); ++k)
			++counts[static_cast<size_t>(at(k).limiter)];
		return counts;
	}

private:
	uint32_t cell_id_ = 0xFFFFFFFFu;
};
