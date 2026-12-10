#pragma once

// Shared by the Growth sub-tab (cell_growth_details.cpp) and its plot panel (cell_growth_plot.cpp).
// make_growth_view() collects every number the tab shows from the cell and its body once per frame, so the
// widgets only format and draw.

#include "../organism_tab.h"
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <entities/cell/cell.h>
#include <entities/cell/cell_settings.h>
#include <entities/growth/growth.h>
#include <initializer_list>

namespace growth_ui
{
	// ── Palette ──────────────────────────────────────────────────────────────
	// Green = mass, blue = the ceiling and its rate. Limiters borrow the Energy tab's status colours.
	inline constexpr ImVec4 col_mass = k_en_col_energy_line;
	inline constexpr ImVec4 col_ceiling = k_col_schedule;

	[[nodiscard]] inline const char* limiter_name(const growth::Limiter limiter)
	{
		switch (limiter)
		{
		case growth::Limiter::Ceiling: return "on schedule";
		case growth::Limiter::RateCap: return "rate cap";
		case growth::Limiter::Energy:  return "starved";
		default:                       return "idle";
		}
	}

	[[nodiscard]] inline const ImVec4& limiter_color(const growth::Limiter limiter)
	{
		switch (limiter)
		{
		case growth::Limiter::Ceiling: return k_en_col_good;
		case growth::Limiter::RateCap: return k_en_col_warn;
		case growth::Limiter::Energy:  return k_en_col_bad;
		default:                       return k_en_col_dim;
		}
	}

	// ── View model ───────────────────────────────────────────────────────────
	struct GrowthView
	{
		// body
		float mass = 0.f;
		float radius = 0.f;

		// schedule
		float ceiling = 0.f;
		float rate = 0.f;               // ceiling rise on the next tick
		float initial_rate = 0.f;       // gene value the rate started from
		float decay = 0.f;              // rate lost per tick
		float ticks_to_plateau = 0.f;   // infinite when decay <= 0
		float plateau_mass = 0.f;       // infinite when decay <= 0
		float plateau_radius = 0.f;
		float bar_scale = 1.f;          // what a full progress bar means: the plateau, or the ceiling when there is none

		// the most recent grow() call
		growth::TickReport tick;
		float rate_cap = 0.f;
		float cost_per_mass = 0.f;
		float invested_energy = 0.f;    // lifetime energy spent on growth

		// capacities are meant to follow body mass
		float expected_max_energy = 0.f;
		float max_energy = 0.f;
		bool  capacity_stale = false;
	};

	[[nodiscard]] inline GrowthView make_growth_view(const Cell& c, const Body& body)
	{
		using G = CellGenome;

		GrowthView v;
		v.mass = body.get_mass();
		v.radius = body.get_radius();

		v.ceiling = c.get_mass_ceiling();
		v.rate = c.get_growth_rate();
		v.initial_rate = c.get<G::InitialGrowthRate>();
		v.decay = c.get<G::GrowthDecay>();
		v.ticks_to_plateau = growth::ticks_until_plateau(v.rate, v.decay);
		v.plateau_mass = growth::plateau_ceiling(v.ceiling, v.rate, v.decay);
		v.plateau_radius = std::isfinite(v.plateau_mass) ? Body::mass_to_radius(v.plateau_mass) : INFINITY;
		v.bar_scale = std::isfinite(v.plateau_mass) ? v.plateau_mass : std::max(v.ceiling, v.mass);

		v.tick = c.last_growth();
		v.rate_cap = CellSettings::growth_rate_cap;
		v.cost_per_mass = CellSettings::growth_cost;
		v.invested_energy = c.total_growth_energy();

		v.max_energy = c.max_energy;
		v.expected_max_energy = v.mass * CellSettings::mass_to_max_energy;
		v.capacity_stale = std::abs(v.max_energy - v.expected_max_energy) > 0.5f
			|| std::abs(c.max_integrity - v.mass * CellSettings::mass_to_max_integrity) > 0.5f
			|| std::abs(c.max_nutrients - v.mass * CellSettings::mass_to_max_nutrients) > 0.5f;
		return v;
	}

	// ── Status pill ──────────────────────────────────────────────────────────

	[[nodiscard]] inline org_ui::Status status_of(const GrowthView& v)
	{
		switch (v.tick.limiter)
		{
		case growth::Limiter::Ceiling: return { "GROWING", k_en_col_good };
		case growth::Limiter::RateCap: return { "RATE-CAPPED", k_en_col_warn };
		case growth::Limiter::Energy:  return { "STARVED", k_en_col_bad };
		default:
			if (v.tick.wanted < 0.f) return { "OVER CEILING", k_en_col_warn };   // e.g. mass was raised by hand
			if (v.rate <= 0.f)       return { "PLATEAU", k_en_col_dim };
			return { "IDLE", k_en_col_dim };
		}
	}

}