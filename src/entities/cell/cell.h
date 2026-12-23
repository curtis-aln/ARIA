#pragma once

#include <algorithm>
#include <cmath>
#include <SFML/Graphics/Color.hpp>
#include <SFML/System/Vector2.hpp>

#include "../genome/cell_genome.h"
#include "../genome/tendon_genome.h"
#include "../growth/growth.h"

#include "cell_settings.h"
#include <array>
#include <cstdint>
#include <string.h>

#include "tendon_links.h"

#include "../../Utils/fast_funcs.h"

class Body;

// Each organism consists of cells which work together via tendons
// Each cell has their own radius and drag  coefficient, as well as cosmetic factors such as color

namespace bite
{

	// Strength of a bite as a multiplier on CellSettings::bite_amount.
	//   energy_frac : cell energy / max energy, 0..1
	//   mass        : the cell's current mass
	//   food_mass   : the food's current mass
	// Can exceed 1 for big, energetic cells. Reaches 0 when the food is too heavy to bite.
	[[nodiscard]] inline float force(const float energy_frac, const float mass, const float food_mass)
	{
		using S = CellSettings;

		const float energy_factor = S::bite_energy_floor
			+ (1.f - S::bite_energy_floor) * std::clamp(energy_frac, 0.f, 1.f);

		const float mass_factor = std::pow(
			std::max(mass, 0.f) / std::max(S::bite_reference_mass, 0.001f),
			S::bite_mass_exponent);

		// 1 when the cell is at least as heavy as the food, falling linearly to 0
		// once the food is `bite_size_tolerance` heavier
		const float ratio = food_mass / std::max(mass, 0.001f);
		const float size_factor = std::clamp(
			(S::bite_ratio_max - ratio) / std::max(S::bite_ratio_max - S::bite_ratio_free, 0.001f),
			0.f, 1.f);

		return energy_factor * mass_factor * size_factor;
	}
}

struct CellExceptions
{
	bool immune = false;
	bool friction_energy_loss = true;
	bool old_age_decay = true;
	bool maintenance_cost = true;
};


struct Cell : public CellGenome, CellSettings
{
	bool seek_newborn_links_ = false;

	float max_nutrients;
	float max_integrity;
	float max_energy;

	float old_age_threshold = 0.f; // the age at which the cell starts to decay, based on its mass

	float env_drag_scale_ = 1.f;

private:
	bool reproduce_ = false; // signals to the protozoa manager that this cell needs an offspring index set
	bool dead_ = false;      // signals that the cell is in its decaying state


	float energy = initial_energy;
	float integrity = max_integrity;

	float mass_curve_ceiling = get<InitialMass>();
	float growth_rate = get<InitialGrowthRate>();
	growth::TickReport last_growth_{};     // what the most recent grow() call decided, for the debug UI
	float total_growth_energy_ = 0.f;      // lifetime energy spent on growth

public:
	uint32_t id_ = 0;        // The unique identifier for this cell
	uint32_t body_id_ = 0;   // Reference to the body 
	TendonLinks tendon_links_; // The tendons that connect this cell to other cells

	float phase_ = 0.f;

	bool immortal_ = false;  // cell is unaffected by death

	// when a tendon is created between this cell and other, the tendons properties
	// will be average between the two cell's tendon genomes
	TendonGenome tendon_genome{};

	// Stomach and food
	uint16_t time_since_last_ate_ = 0;
	uint16_t repro_timer_ = 0;
	float nutrients_ = 0.f;
	uint8_t total_food_eaten_ = 0;

	float sinwave_current_value_ = 0.f; // The sinwave value this cell is currently at, used for calculating drag
	float cell_calculated_drag_ = 0.f; // the drag coefficient produced by this cell

	// Statistics information
	uint32_t internal_clock_ = 0;
	uint8_t  offspring_count = 0;

	float cumulative_collision_damage_ = 0.f;
	float cumulative_tendon_damage_ = 0.f;

	std::array<uint32_t, 8> nearby_food_ids_{};
	int nearby_food_ids_size_ = 0;

	// This keeps track of how many connections this cell has made as a newborn so we can limit it
	uint8_t new_connections_made = 0;

	float old_age_cost_mult = 1; // initially 100%


public:
	float delta_energy = 0.f;
	float delta_integrity = 0.f;

	// cell.h, public section
	std::array<uint32_t, TendonLinks::max_connections> connected_partner_ids_{};

	[[nodiscard]] bool can_eat() const { return time_since_last_ate_ >= digestive_time && nutrients_ < max_nutrients; }

	[[nodiscard]] bool already_connected_to(uint32_t other_id) const
	{
		for (uint8_t i = 0; i < new_connections_made; ++i)
			if (connected_partner_ids_[i] == other_id)
				return true;
		return false;
	}

	void register_connection(uint32_t other_id)
	{
		if (new_connections_made < TendonLinks::max_connections)
			connected_partner_ids_[new_connections_made++] = other_id;
	}

	Cell(const uint32_t body_id = 0)
	{
		body_id_ = body_id;
		tendon_genome.randomize();
	}

	// ------------ Data accessors ------------
	[[nodiscard]] bool is_alive() const { return !dead_; }

	[[nodiscard]] bool should_reproduce() const { return reproduce_; }

	[[nodiscard]] float calculate_sin_output() const;

	[[nodiscard]] float energy_fraction() const
	{
		return max_energy > 0.f ? std::clamp(energy / max_energy, 0.f, 1.f) : 0.f;
	}

	bool should_try_connect_to_others() const;

	[[nodiscard]] float get_integrity() const { return integrity; }
	[[nodiscard]] float get_energy() const { return energy; }
	[[nodiscard]] float get_mass_ceiling() const { return mass_curve_ceiling; }
	[[nodiscard]] float get_growth_rate() const { return growth_rate; }
	[[nodiscard]] const growth::TickReport& last_growth() const { return last_growth_; }
	[[nodiscard]] float total_growth_energy() const { return total_growth_energy_; }

	// ------------ Data setters ------------
	void kill(bool force = false)
	{
		if (!immortal_ || force)
			dead_ = true;
	}
	void force_reproduce() { reproduce_ = true; }
	void change_energy(const float amount) { delta_energy += amount; }
	void change_integrity(const float amount) { delta_integrity += amount; }
	void set_energy(const float amount) { energy = amount; }
	void set_integrity(const float amount) { integrity = amount; }

	// ------------ Cell functionality ------------
	void update_statistics();
	float drag_coeff() const;
	void update_organics(const float mass, CellExceptions exceptions);

	[[nodiscard]] bool eat(const float nutrients);

	void set_init_mass_curve_ceiling();
	static bool consume_food_check(const sf::Vector2f& cell_pos, const sf::Vector2f& food_pos, const float combined_rad);

	void recreate();
	void set_max_energy_nut_integrity(float current_mass);
	void turn_off_reproduction();

	// reproductive
	bool check_sufficient_energy() const { return energy >= (get<BirthEnergyThresh>() * max_energy); }
	bool check_sufficient_integrity() const { return integrity >= (get<BirthIntegrityThresh>() * max_integrity); }
	bool check_sufficient_nutrients() const { return nutrients_ >= (get<BirthNutrientsThresh>() * max_nutrients); }
	bool check_repro_cooldown() const { return repro_timer_ >= repro_cooldown; }

	// ------------ Reproduction diagnostics (for debug UI) ------------
	// [0,1] progress toward each requirement; 1.0 == threshold met
	[[nodiscard]] float energy_progress()    const { return max_energy > 0.f ? std::clamp(energy / (get<BirthEnergyThresh>() * max_energy), 0.f, 1.f) : 1.f; }
	[[nodiscard]] float integrity_progress() const { return max_integrity > 0.f ? std::clamp(integrity / (get<BirthIntegrityThresh>() * max_integrity), 0.f, 1.f) : 1.f; }
	[[nodiscard]] float nutrients_progress() const { return max_nutrients > 0.f ? std::clamp(nutrients_ / (get<BirthNutrientsThresh>() * max_nutrients), 0.f, 1.f) : 1.f; }
	[[nodiscard]] float cooldown_progress()  const { return repro_cooldown > 0 ? std::clamp(static_cast<float>(repro_timer_) / static_cast<float>(repro_cooldown), 0.f, 1.f) : 1.f; }

	[[nodiscard]] float energy_threshold()    const { return get<BirthEnergyThresh>() * max_energy; }
	[[nodiscard]] float integrity_threshold() const { return get<BirthIntegrityThresh>() * max_integrity; }
	[[nodiscard]] float nutrients_threshold() const { return get<BirthNutrientsThresh>() * max_nutrients; }


	float grow(const float body_mass);

	[[nodiscard]] static float old_age_cost_mult_at(uint32_t age);
	[[nodiscard]] static float age_of_full_decay();

	void give_birth_to(Cell& child, const bool mutate);
	
	static sf::Vector2f get_pos_nearby_min_max(const sf::Vector2f parent_pos, float min_radius, float max_mass);

	void mass_maintenance_cost(float mass);


private:
	// ------------ Organics sub-steps, run in this order by update_organics ------------
	void apply_immunity();
	void apply_drag_energy_loss(const bool old_age_decay);
	void apply_old_age_decay(float mass);
	void flush_deltas();
	void check_death();       // returns true (and sets dead_) if energy or integrity hit 0
	void update_reproduction_flag();



	void process_nutrients();
	void repair_integrity();


	

};