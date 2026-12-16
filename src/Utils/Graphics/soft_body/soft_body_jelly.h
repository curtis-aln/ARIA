#pragma once

#include <chrono>
#include <cstdint>
#include <vector>

#include <SFML/System/Vector2.hpp>

#include "soft_body_types.h"

namespace soft_body
{
	// Inertial jelly. Every visible cell carries an interior mass on a spring: when the cell's velocity changes the
	// interior keeps its old momentum, lags behind the membrane and then springs back, overshooting. State is
	// keyed by cell id, grown on demand, and reset when the slot was culled for a frame, reused by a newborn
	// (age went down) or the world was reset (iteration went down). Render thread only.
	class JellySimulator
	{
	public:
		// Adds the lag stretch and interior shift on top of the deformations from the speed stretch.
		// Returns true if any cell got deformed.
		bool step(const std::vector<uint32_t>& ids, const std::vector<uint32_t>& ages,
			const std::vector<sf::Vector2f>& velocities, const std::vector<float>& radii,
			uint64_t iteration, float zoom, std::vector<CellDeformation>& deformations);

	private:
		struct CellState
		{
			sf::Vector2f lag{};             // interior offset from the membrane, in radii
			sf::Vector2f lag_velocity{};
			sf::Vector2f previous_velocity{};
			uint32_t last_seen_frame = 0;
			uint32_t last_age = 0;
			bool initialised = false;
		};

		using Clock = std::chrono::steady_clock;

		static constexpr uint32_t k_max_tracked_id = 1u << 24;   // larger ids (or UINT32_MAX = none) get no jelly

		// Advances the render frame counter and returns the clamped frame time in seconds.
		float begin_frame(uint64_t iteration);
		CellState& state_for(uint32_t id);
		[[nodiscard]] bool must_reset(const CellState& state, uint32_t age) const;
		void integrate(CellState& state, float mass, float dt) const;

		std::vector<CellState> m_states_{};
		Clock::time_point m_last_time_ = Clock::now();
		uint32_t m_frame_ = 0;
		uint64_t m_last_iteration_ = 0;
		bool m_new_sim_tick_ = false;
	};
}