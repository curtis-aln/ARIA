#pragma once
#include <cstdint>

struct FoodResolutionSettings
{
	inline static uint32_t cells_x = (1u << 6); // for morton indexing, must be a power of 2
	inline static uint32_t cells_y = cells_x;     // square worlds
	inline static const uint32_t cell_max_capacity = 6; // inline bucket slots; additional food IDs spill to overflow storage
	inline static const int threads = 16;
};
