// Cell detail: "Death" sub-tab. Left: where the cell is in old age and what it costs per tick.
// Right: the friction-cost multiplier curve and the vitals it drains.
#include "../organism_tab.h"
#include "../../../misc/plot_common.h"
#include <algorithm>
#include <cmath>
#include <cstdio>

using namespace org_ui;

namespace
{
	constexpr float k_mult_plot_share = 0.50f;   // of the panel's free height
	constexpr int   k_curve_points = 96;

	constexpr ImVec4 col_mult = k_en_col_warn;
	constexpr ImVec4 col_energy = k_en_col_energy_line;
	constexpr ImVec4 col_integrity = k_en_col_integrity;

	// First age at which the cost multiplier reaches x2, found by bisecting the real curve (assumes it never
	// falls with age). The upper bound is found by doubling from the onset; infinite if the multiplier is
	// still below x2 at k_max_search_age.
	float age_where_cost_doubles()
	{
		constexpr uint32_t k_max_search_age = 1u << 30;
		constexpr float    k_target = 2.f;

		uint32_t lo = 0;
		uint32_t hi = std::max(1u, static_cast<uint32_t>(CellSettings::old_age_threshold));
		while (Cell::old_age_cost_mult_at(hi) < k_target)
		{
			if (hi >= k_max_search_age)
				return INFINITY;
			lo = hi;
			hi = std::min(hi * 2u, k_max_search_age);
		}

		while (lo < hi)
		{
			const uint32_t mid = lo + (hi - lo) / 2;
			if (Cell::old_age_cost_mult_at(mid) >= k_target) hi = mid;
			else                                             lo = mid + 1;
		}
		return static_cast<float>(lo);
	}

	// ── View model: everything the tab shows, gathered once per frame ────────
	struct DeathView
	{
		float age = 0.f;
		float onset = 0.f;             // CellSettings::old_age_threshold
		float rate = 0.f;              // extra friction-cost multiplier gained per tick past onset
		float age_at_double = INFINITY;

		float cost_mult = 1.f;         // Cell::old_age_cost_mult as stored on the cell
		float friction_base = 0.f;     // sine output * friction_energy_loss_const
		float friction_paid = 0.f;     // base * cost_mult: what apply_drag_energy_loss charges
		float extra = 0.f;             // paid - base: the part that is purely old age

		float energy = 0.f, max_energy = 0.f;
		float integrity = 0.f, max_integrity = 0.f;

		bool alive = true;
		bool immortal = false;
		bool energy_is_nan = false;
	};

	DeathView make_death_view(const Cell& c)
	{
		DeathView v;
		v.age = static_cast<float>(c.internal_clock_);
		v.onset = static_cast<float>(CellSettings::old_age_threshold);
		v.rate = CellSettings::old_age_decay_growth_rate;
		v.age_at_double = age_where_cost_doubles();

		v.cost_mult = c.old_age_cost_mult;
		v.friction_base = c.sinwave_current_value_ * CellSettings::friction_energy_loss_const;
		v.friction_paid = v.friction_base * v.cost_mult;
		v.extra = v.friction_paid - v.friction_base;

		v.energy = c.get_energy();
		v.max_energy = c.max_energy;
		v.integrity = c.get_integrity();
		v.max_integrity = c.max_integrity;

		v.alive = c.is_alive();
		v.immortal = c.immortal_;
		v.energy_is_nan = !std::isfinite(v.energy);
		return v;
	}

	Status death_status(const DeathView& v)
	{
		if (v.energy_is_nan)  return { "ENERGY NaN", k_en_col_bad };
		if (v.immortal)       return { "IMMORTAL", k_en_state_immortal };
		if (!v.alive)         return { "DEAD", k_en_col_bad };
		if (v.energy <= 0.f)  return { "ATROPHYING", k_en_col_bad };
		if (v.age <= v.onset) return { "YOUNG", k_en_col_good };
		return { "AGEING", k_en_col_warn };
	}

	// x range shared by both plots: birth to well past onset, and always past "now"
	float plot_x_hi(const DeathView& v) { return std::max({ v.onset * 2.f, v.age * 1.25f, 100.f }); }

	// ── Left panel ───────────────────────────────────────────────────────────
	void draw_death_bars(const DeathView& v)
	{
		stat_bar("Age", v.age, v.onset, k_col_schedule, 0.f, "%.0f / %.0f onset");
		stat_bar("Energy", v.energy, v.max_energy, col_energy, 0.15f);
		stat_bar("Integrity", v.integrity, v.max_integrity, col_integrity, 0.15f);
		ImGui::Spacing();

		const ImVec4 mult_col = v.cost_mult > 3.f ? k_en_col_bad : (v.cost_mult > 1.01f ? k_en_col_warn : k_en_col_dim);
		const TileSpec to_double = std::isfinite(v.age_at_double)
			? make_tile("age at x2", k_en_col_dim, "%.0f", v.age_at_double)
			: make_tile("age at x2", k_en_col_warn, "never");

		draw_tile_row({
			make_tile("friction cost", mult_col, "x%.2f", v.cost_mult),
			make_tile("extra / tick", mult_col, "%.4f", v.extra),
			to_double });
	}

	void draw_death_schedule(const DeathView& v)
	{
		section("Schedule");
		row("Onset", "age %.0f", v.onset);
		if (v.age < v.onset)
			row("Starts in", "%.0f ticks", v.onset - v.age);
		else
			row("Ageing for", k_en_col_warn, "%.0f ticks", v.age - v.onset);

		if (v.rate > 0.f)
			row("Rate", "+%.3g x / tick", v.rate);
		else
			row("Rate", k_en_col_warn, "0 (no ageing effect)");
	}

	void draw_death_cost(const DeathView& v)
	{
		section("Friction cost");
		row("Base", "%.4f / tick", v.friction_base);
		row("Paid", v.cost_mult > 1.01f ? k_en_col_warn : ImGui::GetStyleColorVec4(ImGuiCol_Text), "%.4f / tick", v.friction_paid);
		ImGui::SetItemTooltip("Base = sine output * friction_energy_loss_const.\n"
			"Paid = base * old_age_cost_mult. The extra grows with ticks past onset, so it only bites once rate * time gets large.");

		if (v.energy_is_nan)
			row("Warning", k_en_col_bad, "energy is not finite");
	}
}

void OrganismTab::draw_cell_detail_death_tab(const Cell& c)
{
	const DeathView view = make_death_view(c);

	draw_status_header("Old age", death_status(view));
	draw_death_bars(view);
	draw_death_schedule(view);
	draw_death_cost(view);
}

// ─────────────────────────────────────────────────────────────────────────────
//  Right-hand panel
// ─────────────────────────────────────────────────────────────────────────────
namespace
{
	// Top plot: the cost multiplier, sampled from the real function (Cell::old_age_cost_mult_at) so it covers
	// the whole life even though the vitals history below only starts when the cell was selected.
	void draw_mult_plot(const DeathView& v, const float x_hi, const float height)
	{
		double age[k_curve_points], mult[k_curve_points];
		double top = v.cost_mult;
		for (int i = 0; i < k_curve_points; ++i)
		{
			age[i] = static_cast<double>(x_hi) * i / (k_curve_points - 1);
			mult[i] = Cell::old_age_cost_mult_at(static_cast<uint32_t>(age[i]));
			top = std::max(top, mult[i]);
		}
		const double margin = std::max(top - 1.0, 0.1) * 0.06;

		if (!ImPlot::BeginPlot("##death_mult", { -1.f, height }, k_embedded_plot_flags))
			return;

		ImPlot::SetupAxes(nullptr, nullptr, ImPlotAxisFlags_NoTickMarks | ImPlotAxisFlags_NoTickLabels, ImPlotAxisFlags_NoTickMarks);
		ImPlot::SetupAxisLimits(ImAxis_X1, 0.0, x_hi, ImGuiCond_Always);
		ImPlot::SetupAxisLimits(ImAxis_Y1, 1.0 - margin, top + margin, ImGuiCond_Always);

		ImPlot::SetNextFillStyle(col_mult, 0.10f);
		ImPlot::PlotShaded("##mult_fill", age, mult, k_curve_points, 1.0);
		ImPlot::SetNextLineStyle(col_mult, 2.f);
		ImPlot::PlotLine("##mult", age, mult, k_curve_points);

		plot_vline("##onset", v.onset, k_plot_ref_colour);
		plot_vline("##now", v.age, k_plot_now_colour);
		plot_dot("##mult_now", v.age, v.cost_mult, col_mult);

		if (ImPlot::IsPlotHovered())
		{
			const double mouse_age = std::max(0.0, ImPlot::GetPlotMousePos().x);
			plot_vline("##hover", mouse_age, k_plot_hover_colour);

			ImGui::BeginTooltip();
			ImGui::TextDisabled("age %.0f", mouse_age);
			ImGui::TextColored(col_mult, "friction cost  x%.2f", Cell::old_age_cost_mult_at(static_cast<uint32_t>(mouse_age)));
			ImGui::EndTooltip();
		}
		ImPlot::EndPlot();
	}

	// One recorded series, read straight out of the ring buffer (no per-frame copy).
	struct VitalSeries
	{
		const DeathHistory* history;
		float DeathSample::* field;
	};

	ImPlotPoint vital_point(const int i, void* user)
	{
		const auto& series = *static_cast<const VitalSeries*>(user);
		const DeathSample& sample = series.history->at(i);
		return { sample.age, sample.*series.field };
	}

	ImPlotPoint vital_baseline(const int i, void* user)
	{
		return { static_cast<const VitalSeries*>(user)->history->at(i).age, 0.0 };
	}

	// Bottom plot: what the decay does to the cell's reserves, recorded while the cell is selected.
	void draw_vitals_plot(const DeathView& v, const DeathHistory& history, const float x_hi)
	{
		if (!ImPlot::BeginPlot("##death_vitals", { -1.f, -1.f }, k_embedded_plot_flags))
			return;

		ImPlot::SetupAxes(nullptr, nullptr, ImPlotAxisFlags_NoTickMarks, ImPlotAxisFlags_NoTickMarks);
		ImPlot::SetupAxisLimits(ImAxis_X1, 0.0, x_hi, ImGuiCond_Always);
		ImPlot::SetupAxisLimits(ImAxis_Y1, -0.03, 1.08, ImGuiCond_Always);

		if (history.size() > 1)
		{
			VitalSeries energy{ &history, &DeathSample::energy };
			VitalSeries integrity{ &history, &DeathSample::integrity };

			ImPlot::SetNextFillStyle(col_energy, 0.12f);
			ImPlot::PlotShadedG("##energy_fill", vital_point, &energy, vital_baseline, &energy, history.size());
			ImPlot::SetNextLineStyle(col_energy, 2.f);
			ImPlot::PlotLineG("##energy", vital_point, &energy, history.size());
			ImPlot::SetNextLineStyle(col_integrity, 2.f);
			ImPlot::PlotLineG("##integrity", vital_point, &integrity, history.size());
		}

		plot_vline("##onset", v.onset, k_plot_ref_colour);
		plot_vline("##now", v.age, k_plot_now_colour);

		if (!history.empty() && ImPlot::IsPlotHovered())
		{
			const int nearest = nearest_sorted_index(history.size(), ImPlot::GetPlotMousePos().x,
				[&](const int i) { return static_cast<double>(history.at(i).age); });
			const DeathSample& sample = history.at(nearest);
			plot_vline("##hover", sample.age, k_plot_hover_colour);

			ImGui::BeginTooltip();
			ImGui::TextDisabled("age %.0f  (%.0f ticks ago)", sample.age, v.age - sample.age);
			ImGui::TextColored(col_energy, "energy     %.1f%%", sample.energy * 100.f);
			ImGui::TextColored(col_integrity, "integrity  %.1f%%", sample.integrity * 100.f);
			ImGui::TextColored(col_mult, "cost mult  x%.2f", Cell::old_age_cost_mult_at(static_cast<uint32_t>(sample.age)));
			ImGui::EndTooltip();
		}
		ImPlot::EndPlot();
	}
}

void OrganismTab::draw_death_panel(const Cell& c)
{
	const DeathView view = make_death_view(c);
	const float x_hi = plot_x_hi(view);

	const PlotPanel panel("CL_death_plot");

	ImGui::TextDisabled("Old age  friction cost multiplier vs age");
	draw_legend({ { "cost multiplier", col_mult } }, "(whole life; faint line = onset)");

	const float mult_height = upper_plot_height(k_mult_plot_share);
	if (ImPlot::BeginAlignedPlots("##death_plots"))
	{
		draw_mult_plot(view, x_hi, mult_height);
		draw_legend({ { "energy", col_energy },{ "integrity", col_integrity } }, "(solid = recorded while selected)");
		draw_vitals_plot(view, m_death_history_, x_hi);
		ImPlot::EndAlignedPlots();
	}
}

// ─────────────────────────────────────────────────────────────────────────────
//  Recorder: runs every frame, whatever tab is open, for whichever cell is selected
// ─────────────────────────────────────────────────────────────────────────────
void OrganismTab::record_death_history(const OrganismTracker& tracker)
{
	const int idx = m_sel_cell_idx_;
	if (idx < 0 || idx >= static_cast<int>(tracker.cells.size()))
		return;

	const Cell& cell = tracker.cells[idx];
	const float integrity_fraction = cell.max_integrity > 0.f ? std::clamp(cell.get_integrity() / cell.max_integrity, 0.f, 1.f) : 0.f;
	m_death_history_.record(cell.id_, { static_cast<float>(cell.internal_clock_), cell.energy_fraction(), integrity_fraction });
}