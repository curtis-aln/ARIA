#pragma once

#include <cmath>
#include <cstdint>
#include <vector>

// Symmetric 2x2 matrix applied to sprite offsets from the cell centre (identity by default), plus the
// interior shift applied to the absorb and body passes only (the membrane stays put).
struct CellDeformation
{
	float xx = 1.f, xy = 0.f, yy = 1.f;
	float interior_shift_x = 0.f, interior_shift_y = 0.f;   // world units

	// Adds a stretch of `amount` along the unit direction (dir_x, dir_y). Volume follows volume_preservation.
	void add_directional_stretch(const float dir_x, const float dir_y, const float amount, const float volume_preservation)
	{
		const float along = 1.f + amount;
		const float across = std::pow(along, -volume_preservation);
		const float extra = along - across;
		xx += across - 1.f + extra * dir_x * dir_x;
		xy += extra * dir_x * dir_y;
		yy += across - 1.f + extra * dir_y * dir_y;
	}
};

// Contact fans, parallel to the render arrays. point_count[i] == 0 means cell i is drawn as a plain quad,
// otherwise as a fan whose ring points are scaled by edge_scales[first_scale[i] .. + point_count[i]).
struct ContactFans
{
	std::vector<uint8_t>  point_count{};
	std::vector<uint32_t> first_scale{};
	std::vector<float>    edge_scales{};
	bool any = false;

	void clear()
	{
		point_count.clear();
		edge_scales.clear();
		any = false;
	}
};