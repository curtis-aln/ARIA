#pragma once
#include "../cell/cell.h"
#include "matter_settings.h"

struct CellMatter : CellMatterSettings
{
	bool dead = false;

	uint32_t id_ = 0;
	uint32_t body_id_ = 0;

	uint8_t  inner_gray_ = 0;
	uint8_t  outer_gray_ = 0;
	uint32_t time_alive = 0;

	// the cell matter's desired mass is the mass it will grow to over time, based on the mass of the cell that created it
	float start_mass_ = 0.f;
	float desired_mass_ = 0.f;

	// the color the cell had at the moment it died, faded out over color_transition_frames
	sf::Color original_inner_{};
	sf::Color original_outer_{};

	// cached results, only recomputed when time_alive advances during the fade window
	sf::Color cached_inner_{};
	sf::Color cached_outer_{};
	bool fade_complete_ = false; // once true, cached_* are final and update() stops touching them


	CellMatter()
	{
		set_desired_mass();
	}


	void reset_cell_matter()
	{
		time_alive = 0;

		start_mass_ = 0.f;
		set_desired_mass();

		dead = false;
		fade_complete_ = false;
	}


	sf::Color inner_color() const { return cached_inner_; }
	sf::Color outer_color() const { return cached_outer_; }

	void set_desired_mass()
	{
		desired_mass_ = Random::rand_range<float>(min_mass, max_mass);
	}

	void update(Body* body)
	{
		time_alive++;
		body->apply_drag(drag_coefficient);

		// Alive for max_time_to_live, then decays for fade_out_frames before it is removed
		dead = time_alive > static_cast<uint32_t>(max_time_to_live) + fade_out_frames;

		const float decay = decay_progress();

		if (!fade_complete_ || decay > 0.f)
			recompute_colors(decay);

		recalculate_size(body, decay);
	}

	void set_cell_matter_properties(sf::Color original_color_inner, sf::Color original_color_outer)
	{
		inner_gray_ = Random::rand_range<uint8_t>(min_gray, max_gray);
		outer_gray_ = Random::rand_range<uint8_t>(min_gray, max_gray);

		original_inner_ = original_color_inner;
		original_outer_ = original_color_outer;

		time_alive = 0;
		fade_complete_ = false;

		recompute_colors(); // seed cache immediately so inner_color()/outer_color() are valid right away
	}

	// 0 while alive, rising to 1 across the fade-out window
	float decay_progress() const
	{
		if (time_alive <= max_time_to_live || fade_out_frames == 0)
			return 0.f;

		return std::min(1.f, static_cast<float>(time_alive - max_time_to_live) / static_cast<float>(fade_out_frames));
	}
private:


	void recompute_colors(const float decay = 0.f)
	{
		const float alpha_scale = 1.f - decay;

		if (time_alive >= static_cast<uint32_t>(color_transition_frames))
		{
			// grey fade-in finished; only the alpha can still change (during decay)
			cached_inner_ = sf::Color(inner_gray_, inner_gray_, inner_gray_, static_cast<uint8_t>(transparency_inner * alpha_scale));
			cached_outer_ = sf::Color(outer_gray_, outer_gray_, outer_gray_, static_cast<uint8_t>(transparency_outer * alpha_scale));
			fade_complete_ = true;
			return;
		}

		const float t = static_cast<float>(time_alive) * inv_color_transition_frames;

		cached_inner_ = lerp_to_gray(original_inner_, inner_gray_, transparency_inner * alpha_scale, t);
		cached_outer_ = lerp_to_gray(original_outer_, outer_gray_, transparency_outer * alpha_scale, t);
	}

	void recalculate_size(Body* body, const float decay) const
	{
		// Growth is cheap to approximate, so it updates rarely; decay is a visible shrink, so it updates often
		const uint32_t interval = decay > 0.f ? 4u : 30u;

		if (time_alive % interval != 0 || max_time_to_live <= 0)
			return;

		float mass;
		if (decay > 0.f)
		{
			// shrink from the fully grown mass down to a fraction of it
			const float end_mass = desired_mass_ * decay_end_mass_fraction;
			mass = desired_mass_ + (end_mass - desired_mass_) * decay;
		}
		else
		{
			const float t = std::min(1.f, static_cast<float>(time_alive) / static_cast<float>(max_time_to_live));
			mass = start_mass_ + (desired_mass_ - start_mass_) * t;
		}

		body->set_mass(std::max(mass, 1.f)); // never let mass reach 0
		body->set_radius();
	}

	static sf::Color lerp_to_gray(sf::Color original, uint8_t target_gray, float alpha, float t)
	{
		const float r = original.r + (target_gray - static_cast<float>(original.r)) * t;
		const float g = original.g + (target_gray - static_cast<float>(original.g)) * t;
		const float b = original.b + (target_gray - static_cast<float>(original.b)) * t;

		return sf::Color(static_cast<uint8_t>(r), static_cast<uint8_t>(g), static_cast<uint8_t>(b), static_cast<uint8_t>(alpha));
	}
};