#pragma once


struct CellManagerStatistics
{
	float min_speed = 0.f;

	uint16_t longest_lived_ever = 0;

	int   total_deaths = 0;  // increments whenever a cell dies
	int   cell_count = 0;
	int   cell_matter_count = 0;
	int   tendon_count = 0;

	int   peak_protozoa_ever = 0;
	uint32_t   highest_generation_ever = 0;
	int   most_offspring_ever = 0;

	int container_size_read = 0;
	float average_generation = 0.f;
	float average_cells_per_protozoa = 0.f;
	float average_offspring_count = 0.f;
	float average_mutation_strength = 0.f;
	float average_energy = 0.f;
	float average_tendon_count = 0.f;
	float energy_efficiency = 0.f;
	float average_lifetime = 0.f;

	float tendon_breaking_length = 0.f;
	float tendon_breaking_force = 0.f;
	float tendon_work_const = 0.f;
	float tendon_damage_threshold = 0.f;

	// hundered frame
	float births_per_hundered_frames = 0.f;
	float deaths_per_hundered_frames = 0.f;
	float non_repro_deaths_per_hundered_frames = 0.f;
	float infant_mortality_rate = 0.f;

	int infant_deaths_this_window = 0;
	int non_repro_deaths_this_window = 0;
	int deaths_this_window = 0;
	int births_this_window = 0;

	void reset()
	{
		min_speed = 0.f;
		longest_lived_ever = 0;
		total_deaths = 0;
		cell_count = 0;
		cell_matter_count = 0;
		tendon_count = 0;
		peak_protozoa_ever = 0;
		highest_generation_ever = 0;
		most_offspring_ever = 0;
		container_size_read = 0;
		average_generation = 0.f;
		average_cells_per_protozoa = 0.f;
		average_offspring_count = 0.f;
		average_mutation_strength = 0.f;
		average_energy = 0.f;
		average_tendon_count = 0.f;
		energy_efficiency = 0.f;
		average_lifetime = 0.f;
		tendon_breaking_length = 0.f;
		tendon_breaking_force = 0.f;
		tendon_work_const = 0.f;
		tendon_damage_threshold = 0.f;
		births_per_hundered_frames = 0.f;
		deaths_per_hundered_frames = 0.f;
		non_repro_deaths_per_hundered_frames = 0.f;
		infant_mortality_rate = 0.f;
		infant_deaths_this_window = 0;
		non_repro_deaths_this_window = 0;
		deaths_this_window = 0;
		births_this_window = 0;
	}
};
