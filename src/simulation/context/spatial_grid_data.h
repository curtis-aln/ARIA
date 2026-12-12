#pragma once

struct SpatialGridData
{
	uint32_t cells_x;
	uint32_t cells_y;
	uint32_t cell_max_capacity;
	float world_width;
	float world_height;

	float cell_width;
	float cell_height;

	int total = 0, max_in = 0, full = 0, empty = 0;
	float inv = 0.f;
};