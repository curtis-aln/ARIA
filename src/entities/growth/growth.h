#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>

// The growth model, as pure functions: no state, no Cell, no UI.
//
// Anything that grows (cells now, tendons later) keeps two numbers:
//   ceiling - the mass it is allowed to have right now
//   rate    - how much the ceiling rises on the next tick
// Every tick the ceiling rises by `rate`, then `rate` decays by a fixed amount (never below 0), so the
// ceiling follows a schedule that levels off at a plateau. Actual mass chases the ceiling and is held
// back by whichever is smallest of: the gap to the ceiling, the per-tick rate cap, or what the energy
// on hand can pay for. resolve() does that arbitration and names the winner, so the UI and the sim
// share one implementation.
namespace growth
{
	// What stopped (or didn't stop) the mass gained this tick from being bigger.
	enum class Limiter : uint8_t
	{
		Idle,      // nothing to grow into: mass is already at or above the ceiling
		Ceiling,   // growing as fast as the schedule allows (the healthy case)
		RateCap,   // the ceiling is running ahead faster than the per-tick cap lets mass follow
		Energy,    // starved: the energy on hand pays for less than the schedule wants
		Count
	};

	// Everything resolve() decided for one tick.
	struct TickReport
	{
		float   wanted = 0.f;      // ceiling - mass, before this tick's growth
		float   affordable = 0.f;  // mass the energy on hand could pay for
		float   delta_mass = 0.f;  // mass actually gained
		Limiter limiter = Limiter::Idle;
	};

	[[nodiscard]] constexpr TickReport resolve(const float wanted, const float rate_cap, const float affordable)
	{
		TickReport report{ wanted, affordable, 0.f, Limiter::Idle };
		if (wanted <= 0.f)
			return report;

		// Ties go to the more informative cause: starved beats capped beats on-schedule
		if (affordable <= wanted && affordable <= rate_cap) report.limiter = Limiter::Energy;
		else if (rate_cap <= wanted)                        report.limiter = Limiter::RateCap;
		else                                                report.limiter = Limiter::Ceiling;

		report.delta_mass = std::max(0.f, std::min({ wanted, rate_cap, affordable }));
		return report;
	}

	// ---- Forward projection of the schedule ---------------------------------------------------
	// Starting from "ceiling now, rate now", the next ticks add rate, rate-decay, rate-2*decay, ...
	// until the term reaches 0. These work from the live state rather than from age and gene values,
	// so they stay right when the cell is inspected mid-life or its genes were edited.

	// Number of future ticks that still raise the ceiling. Infinite when the rate never decays.
	[[nodiscard]] inline float ticks_until_plateau(const float rate, const float decay)
	{
		if (rate <= 0.f) return 0.f;
		if (decay <= 0.f) return std::numeric_limits<float>::infinity();
		return std::ceil(rate / decay);
	}

	// Total the ceiling rises over the next `ticks` ticks.
	[[nodiscard]] inline float ceiling_gain_after(const float rate, const float decay, const float ticks)
	{
		if (rate <= 0.f || ticks <= 0.f) return 0.f;
		if (decay <= 0.f) return rate * ticks;

		const float n = std::min(ticks, std::ceil(rate / decay));
		return n * rate - decay * n * (n - 1.f) * 0.5f;   // sum of rate - i*decay for i = 0..n-1
	}

	// The rate after `ticks` more ticks of decay.
	[[nodiscard]] inline float rate_after(const float rate, const float decay, const float ticks)
	{
		return std::max(0.f, rate - decay * ticks);
	}

	// Where the ceiling levels off (infinite when the rate never decays and is still positive).
	[[nodiscard]] inline float plateau_ceiling(const float ceiling, const float rate, const float decay)
	{
		return ceiling + ceiling_gain_after(rate, decay, std::numeric_limits<float>::infinity());
	}
}
