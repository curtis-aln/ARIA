#pragma once

#include <algorithm>
#include <Utils/ring_buffer.h>

// What the Energy tab remembers about the selected organism. Values are fractions (0..1) of organism capacity
// taken at sample time, so the graph stays comparable when cells are added or removed.
struct EnergySeries
{
	enum Series : int { Energy, Nutrients, Integrity, CellMin, CellMean, CellMax, SeriesCount };

	// Energy, Nutrients and Integrity are the organism gauges; the rest describe the spread of per-cell energy.
	static constexpr int gauge_count = 3;
};

struct EnergySample
{
	float tick;                                // monotonic UI-side tick (exact in float up to ~16.7M)
	float v[EnergySeries::SeriesCount];
};

class EnergyHistory : public RingBuffer<EnergySample, 4096>, public EnergySeries
{
public:
	// Least-squares slope (value change per tick) over the last `max_samples` samples.
	// Returns 0 until there are enough samples to say anything.
	[[nodiscard]] float slope(const Series series, const int max_samples) const
	{
		const int n = std::min(size(), max_samples);
		if (n < 4)
			return 0.f;

		const int first = size() - n;
		const double x0 = at(first).tick;
		double sx = 0, sy = 0, sxx = 0, sxy = 0;
		for (int k = first; k < size(); ++k)
		{
			const double x = at(k).tick - x0;
			const double y = at(k).v[series];
			sx += x; sy += y; sxx += x * x; sxy += x * y;
		}
		const double denominator = n * sxx - sx * sx;
		if (denominator < 1e-9)
			return 0.f;
		return static_cast<float>((n * sxy - sx * sy) / denominator);
	}
};