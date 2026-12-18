#pragma once

#include <vector>


struct WorldStatistics
{
	int   mouse_mode = -1;      // 0 = Add, 1 = Remove
	float mouse_intensity = 1;
	float mouse_radius = 300.f;

	int structure_mode = 0;

	float frames_per_generation = -1.f; // negative = undefined
	float tracked_generation = 0.f;
	float frames_since_last_gen_change = 0.f;

	int iterations_ = 0;
	float iterations_per_second = 0;

	int highlighted_cells = 0;
	int highlighted_food = 0;

	std::vector<float> gen_data{};

	float tracked_generation_ = 0.f;
	float frames_since_last_gen_change_ = 0.f;

	float iteration_clock_dt = 0.f; // time since last iteration, in seconds

	void reset()
	{
		frames_per_generation = -1.f;
		tracked_generation = 0.f;
		frames_since_last_gen_change = 0.f;

		iterations_ = 0;
		iterations_per_second = 0;

		highlighted_cells = 0;
		highlighted_food = 0;

		gen_data.clear();

		tracked_generation_ = 0.f;
		frames_since_last_gen_change_ = 0.f;
	}
};