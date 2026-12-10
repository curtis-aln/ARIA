#pragma once

#include <cstdint>
#include <Utils/ring_buffer.h>

// Samples of one cell's vitals, taken only while that cell is selected. Starts over when the selection changes
// or the cell's clock runs backwards (pool slot recycled), and keeps one sample per SampleInterval ticks so the
// buffer spans a whole life instead of a few seconds of frames. Sample needs a float `age` (the cell's internal clock).
template <typename Sample, int Capacity, int SampleInterval>
class SelectedCellHistory : public RingBuffer<Sample, Capacity>
{
public:
	static constexpr float sample_interval = static_cast<float>(SampleInterval);

	// Call every frame with the selected cell.
	void record(const uint32_t cell_id, const Sample& sample)
	{
		if (cell_id != cell_id_ || (!this->empty() && sample.age < this->newest().age))
		{
			this->clear();
			cell_id_ = cell_id;
		}
		if (!this->empty() && sample.age - this->newest().age < sample_interval)
			return;
		this->push(sample);
	}

private:
	uint32_t cell_id_ = 0xFFFFFFFFu;
};