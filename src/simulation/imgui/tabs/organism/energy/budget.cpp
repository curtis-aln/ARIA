// Energy tab: Budget card (flows, trend, ETAs) and the shared Constants table.
#include "../organism_tab.h"
#include <cmath>
#include <cstdio>

using namespace org_ui;

namespace
{
	constexpr float k_zero_eps = 1e-6f;               // values closer to zero than this are "no change"
	constexpr float k_starve_urgent_frames = 1000.f;  // ETAs below this many frames are coloured as urgent

	struct Eta
	{
		char   text[24];
		ImVec4 color;
	};

	void format_frames(char* out, const size_t size, const float frames)
	{
		if (!std::isfinite(frames) || frames < 0.f) std::snprintf(out, size, "--");
		else if (frames > 99999.f)                  std::snprintf(out, size, ">99999 fr");
		else                                        std::snprintf(out, size, "%.0f fr", frames);
	}

	// Green when rising, red when falling, dim when flat
	ImVec4 signed_value_color(const float value)
	{
		if (value > k_zero_eps)  return k_en_col_good;
		if (value < -k_zero_eps) return k_en_col_bad;
		return k_en_col_dim;
	}

	// ── Projections (from the measured energy trend) ─────────────────────────
	// How long until the organism's energy runs out, if the current trend continues
	Eta compute_starve_eta(const EnergyStats& stats)
	{
		const float fill = stats.fill_fraction[EnergyHistory::Energy];
		const float slope = stats.slope_per_tick[EnergyHistory::Energy];

		Eta eta{ "--", k_en_col_dim };
		if (fill <= 0.f)
		{
			std::snprintf(eta.text, sizeof eta.text, "empty");
			eta.color = k_en_col_bad;
		}
		else if (slope * 100.f < -k_trend_eps)
		{
			const float frames_left = fill / -slope;
			format_frames(eta.text, sizeof eta.text, frames_left);
			eta.color = frames_left < k_starve_urgent_frames ? k_en_col_bad : k_en_col_warn;
		}
		return eta;
	}

	// How long until the organism's energy reaches the reproduction threshold, if the trend continues
	Eta compute_repro_eta(const EnergyStats& stats)
	{
		const float fill = stats.fill_fraction[EnergyHistory::Energy];
		const float threshold = stats.repro_threshold_fraction[EnergyHistory::Energy];
		const float slope = stats.slope_per_tick[EnergyHistory::Energy];

		Eta eta{ "--", k_en_col_dim };
		if (threshold > 0.f && fill >= threshold)
		{
			std::snprintf(eta.text, sizeof eta.text, "now");
			eta.color = k_en_col_good;
		}
		else if (threshold > 0.f && slope * 100.f > k_trend_eps)
		{
			format_frames(eta.text, sizeof eta.text, (threshold - fill) / slope);
			eta.color = k_en_col_good;
		}
		return eta;
	}

	// Instantaneous per-frame flows plus the measured energy trend
	void draw_budget_flows(const EnergyStats& stats, const OrganismTracker& tracker)
	{
		row_right("Net dE", signed_value_color(stats.net_energy_delta), "%+.3f", stats.net_energy_delta);
		row_right("Spring drain", tracker.spring_total_work_done > k_zero_eps ? k_en_col_bad : k_en_col_dim,
			"%.3f", -tracker.spring_total_work_done);
		row_right("dIntegrity", signed_value_color(stats.net_integrity_delta), "%+.3f", stats.net_integrity_delta);

		// The trend is stored as fill fraction per tick; show absolute energy per 100 frames
		const float energy_trend_per_100 = stats.slope_per_tick[EnergyHistory::Energy] * 100.f * tracker.max_energy;
		row_right("dE / 100 fr", signed_value_color(energy_trend_per_100), "%+.2f", energy_trend_per_100);
	}
}

// ─────────────────────────────────────────────────────────────────────────────
//  Budget card: instantaneous flows + measured trend + ETAs
// ─────────────────────────────────────────────────────────────────────────────
void OrganismTab::draw_energy_budget(const EnergyStats& stats, const OrganismTracker& tracker,
	const bool constants_in_tooltip)
{
	if (begin_card("EN_budget", k_en_budget_w))
	{
		ImGui::TextDisabled("Budget  (per frame)");

		// When the Constants card is hidden for lack of width, offer the table as a hover tooltip instead
		if (constants_in_tooltip)
		{
			ImGui::SameLine();
			ImGui::TextDisabled("(?)");
			if (ImGui::IsItemHovered())
			{
				ImGui::BeginTooltip();
				ImGui::TextDisabled("Constants");
				ImGui::Separator();
				draw_energy_constants();
				ImGui::EndTooltip();
			}
		}
		ImGui::Separator();

		draw_budget_flows(stats, tracker);

		section("Projection  (from trend)");
		const Eta starve = compute_starve_eta(stats);
		const Eta repro = compute_repro_eta(stats);
		row_right("Starve in", starve.color, "%s", starve.text);
		row_right("Repro in", repro.color, "%s", repro.text);

		ImGui::Spacing();
		ImGui::TextDisabled("Energy %.0f%%  /  repro at %.0f%%",
			stats.fill_fraction[EnergyHistory::Energy] * 100.f,
			stats.repro_threshold_fraction[EnergyHistory::Energy] * 100.f);
	}
	ImGui::EndChild();
}

// ─────────────────────────────────────────────────────────────────────────────
//  Constants (used by the Constants card and by the Budget "(?)" tooltip)
// ─────────────────────────────────────────────────────────────────────────────
void OrganismTab::draw_energy_constants()
{
	ImGui::TextDisabled("Conversion (per frame, per cell)");
	row_right("Nutrients -> Energy", "%.5f", CellSettings::nutrients_conversion_rate);
	row_right("Energy -> Integrity", "%.5f", CellSettings::energy_repair_rate);
	row_right("Spring work cost", "%.5f", SpringSettings::spring_work_const);

	ImGui::Spacing();
	ImGui::TextDisabled("Limits (per cell)");
	row_right("Initial energy", "%.1f", CellSettings::initial_energy);
}