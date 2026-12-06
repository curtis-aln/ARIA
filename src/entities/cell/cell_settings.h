#pragma once
#include <cstdint>

struct CellSettings
{

	inline static float spawn_radius; // during the protozoa creation, cells are spawned in a circle of this radius

	inline static size_t repro_cooldown; // how long a cell has to wait before it can reproduce again
	inline static float digestive_time; // how long it takes for a cell to digest food before it can eat again

	inline static int infant_time; // how long a cell is an infant for
	inline static constexpr int infant_check_interval = 20; // how often to check for newborn connections, in frames

	// Energy, nutrients, and integrity
	inline static float initial_energy; // energy the protozoa spawn with
	inline static float initial_integrity = 100.f;

	inline static float energy_repair_rate;
	inline static float nutrients_conversion_rate;

	inline static float friction_energy_loss_const;

	inline static int death_age_threshold = 8000;
	inline static float death_integrity_rate = 0.004f;
	inline static float death_decay_growth = 0.001f; // extra multiplier per tick past the threshold


	inline static float drag_min = 0.00f; // glide
	inline static float drag_max = 0.9f;  // grip

	inline static constexpr float mass_to_max_energy = 1.0f; // how much energy a cell can store per unit of mass
	inline static constexpr float mass_to_max_nutrients = 1.0f; // how much nutrients a cell can store per unit of mass
	inline static constexpr float mass_to_max_integrity = 1.0f; // how much integrity a cell can store per unit of mass

	inline static const float growth_cost = .1f;
	inline static const float growth_rate_cap = 2.f;

	// Bite force
	inline static float bite_amount = 5.0f; // nutrients per bite at bite_reference_mass
	inline static float bite_energy_floor = 0.25f; // force multiplier of a cell with 0 energy (runs floor..1 as energy fills)
	inline static float bite_reference_mass = 110.f;  // cell mass at which the mass factor is exactly 1
	inline static float bite_size_tolerance = 15.f;  // food this much heavier than the cell is unbitable; equal or lighter food is unpenalised
	inline static float bite_min_force = 0.1f;  // below this the bite doesn't happen at all
	inline static float bite_mass_exponent = 1.f;   // 1 = linear, <1 = diminishing returns, >1 = big cells snowball
};