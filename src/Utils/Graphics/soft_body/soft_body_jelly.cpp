#include "soft_body_jelly.h"

#include <algorithm>
#include <cmath>

#include "soft_body_math.h"

namespace soft_body
{
	namespace
	{
		constexpr float k_max_frame_dt = 0.05f;
		constexpr float k_min_axis_scale = 0.55f;
		constexpr float k_max_axis_scale = 1.6f;
		constexpr float k_min_mass = 0.25f;
		constexpr float k_max_mass = 4.f;
		constexpr float k_negligible_lag = 1e-4f;
	}

	float JellySimulator::begin_frame(const uint64_t iteration)
	{
		const auto now = Clock::now();
		const float dt = std::min(std::chrono::duration<float>(now - m_last_time_).count(), k_max_frame_dt);
		m_last_time_ = now;
		++m_frame_;

		if (iteration < m_last_iteration_)
			m_states_.clear();   // world reset
		m_new_sim_tick_ = iteration != m_last_iteration_;
		m_last_iteration_ = iteration;
		return dt;
	}

	JellySimulator::CellState& JellySimulator::state_for(const uint32_t id)
	{
		if (id >= m_states_.size())
			m_states_.resize(std::max<size_t>(id + 1, m_states_.size() + m_states_.size() / 2));
		return m_states_[id];
	}

	bool JellySimulator::must_reset(const CellState& state, const uint32_t age) const
	{
		return !state.initialised || state.last_seen_frame + 1 != m_frame_ || age < state.last_age;
	}

	void JellySimulator::integrate(CellState& state, const float mass, const float dt) const
	{
		using S = SoftBodySettings;
		const float spring = S::jelly_spring / mass;
		const float damping = S::jelly_damping / std::sqrt(mass);

		state.lag_velocity += (-spring * state.lag - damping * state.lag_velocity) * dt;
		state.lag += state.lag_velocity * dt;

		const float length = std::hypot(state.lag.x, state.lag.y);
		if (length > S::jelly_max_lag)
			state.lag *= S::jelly_max_lag / length;
	}

	bool JellySimulator::step(const std::vector<uint32_t>& ids, const std::vector<uint32_t>& ages,
		const std::vector<sf::Vector2f>& velocities, const std::vector<float>& radii,
		const uint64_t iteration, const float zoom, std::vector<CellDeformation>& deformations)
	{
		using S = SoftBodySettings;
		const float dt = begin_frame(iteration);

		const size_t cell_count = deformations.size();
		if (S::jelly_impulse <= 0.f || cell_count == 0 || ids.size() < cell_count || ages.size() < cell_count)
			return false;

		float radius_sum = 0.f;
		for (size_t i = 0; i < cell_count; ++i)
			radius_sum += radii[i];
		const float mean_radius = std::max(radius_sum / static_cast<float>(cell_count), 1e-4f);
		const float inverse_speed_scale = 1.f / std::max(S::stretch_speed_full, 1e-3f);

		bool any = false;
		for (size_t i = 0; i < cell_count; ++i)
		{
			const uint32_t id = ids[i];
			const float radius = radii[i];
			const float fade = screen_fade(radius, zoom);
			if (id >= k_max_tracked_id || fade <= 0.f || radius <= 0.f)
				continue;

			CellState& state = state_for(id);
			const uint32_t age = ages[i];
			if (must_reset(state, age))
			{
				state = {};
				state.initialised = true;
				state.previous_velocity = velocities[i];
			}
			else if (m_new_sim_tick_)
			{
				// the interior keeps its old momentum, so a velocity change kicks it the other way
				const sf::Vector2f velocity_change = velocities[i] - state.previous_velocity;
				state.lag_velocity -= velocity_change * (S::jelly_impulse * inverse_speed_scale / radius);
				state.previous_velocity = velocities[i];
			}

			// no mass in the snapshot yet: estimate it from the radius relative to the visible mean
			const float mass = std::clamp(std::pow(radius / mean_radius, 2.f * S::mass_exponent), k_min_mass, k_max_mass);
			integrate(state, mass, dt);
			state.last_seen_frame = m_frame_;
			state.last_age = age;

			const float lag_length = std::hypot(state.lag.x, state.lag.y);
			if (lag_length < k_negligible_lag)
				continue;

			CellDeformation& d = deformations[i];
			d.add_directional_stretch(state.lag.x / lag_length, state.lag.y / lag_length,
				lag_length * fade, S::volume_preservation);
			d.interior_shift_x = state.lag.x * radius * S::interior_shift * fade;
			d.interior_shift_y = state.lag.y * radius * S::interior_shift * fade;
			clamp_principal_stretches(d, k_min_axis_scale, k_max_axis_scale);
			any = true;
		}
		return any;
	}
}