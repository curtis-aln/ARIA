#include "pheromone_grid.h"

#include <Imgui.h>

void PheromoneGrid::bake_pixels()
{
    bake_scale_ = max_pheromone > 0.f ? 255.f / max_pheromone : 0.f;
    run(Task::Bake);
    baked_version_ = version_;
}


void PheromoneGrid::resize_pixels()
{
    pixel_buffer.assign(static_cast<size_t>(CellsX) * CellsY, 0u);
    baked_version_ = 0;   // force a bake on the next request
}

PheromoneStats PheromoneGrid::compute_stats() const
{
	PheromoneStats s;
	for (uint32_t cy = 0; cy < CellsY; ++cy)
	{
		const float* row = &front[static_cast<size_t>(cy + 1) * PaddedW + 1];
		for (uint32_t cx = 0; cx < CellsX; ++cx)
		{
			const float v = row[cx];
			s.total += v;
			s.max = std::max(s.max, v);
			s.active += v > 0.f;
		}
	}
	return s;
}