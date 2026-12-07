// Cell detail: "Death" sub-tab. Left-hand panel tracks the old-age decay (the friction cost multiplier, what it
// costs per tick, and the vitals it eventually drains); the right-hand panel plots the multiplier curve and the vitals.
#include "growth_ui_common.h"     // palette + row/section/tile helpers, shared with the Growth tab
#include "../plot_common.h"
#include <algorithm>
#include <cmath>
#include <cstdio>

using namespace growth_ui;

namespace
{
	constexpr ImPlotFlags k_plot_flags = ImPlotFlags_NoMenus | ImPlotFlags_NoBoxSelect |
		ImPlotFlags_NoMouseText | ImPlotFlags_NoLegend | ImPlotFlags_NoInputs;
	constexpr float k_mult_plot_share = 0.50f;   // of the panel's free height

	constexpr ImVec4 col_mult = k_en_col_warn;
	constexpr ImVec4 col_energy = k_en_col_energy_line;
	constexpr ImVec4 col_integrity = k_en_col_integrity;

	// ── View model: everything the tab shows, gathered once per frame ────────
	struct DeathView
	{
		float age = 0.f;
		float onset = 0.f;             // old_age_threshold
		float rate = 0.f;              // extra friction-cost multiplier gained per tick past onset

		float cost_mult = 1.f;         // Cell::old_age_cost_mult as stored on the cell
		float friction_base = 0.f;     // sine output * friction_energy_loss_const
		float friction_paid = 0.f;     // base * cost_mult, what apply_drag_energy_loss charges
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
		if (v.energy_is_nan)    return { "ENERGY NaN", k_en_col_bad };
		if (v.immortal)         return { "IMMORTAL", k_en_state_immortal };
		if (!v.alive)           return { "DEAD", k_en_col_bad };
		if (v.energy <= 0.f)    return { "ATROPHYING", k_en_col_bad };
		if (v.age <= v.onset)   return { "YOUNG", k_en_col_good };
		return { "AGEING", k_en_col_warn };
	}

	// x range shared by both plots: birth to well past onset, and always past "now"
	float plot_x_hi(const DeathView& v)
	{
		return std::max({ v.onset * 2.f, v.age * 1.25f, 100.f });
	}

	// ── Left panel pieces ────────────────────────────────────────────────────
	void draw_death_header(const DeathView& v)
	{
		const Status status = death_status(v);
		const ImVec2 line = ImGui::GetCursorScreenPos();
		const ImVec2 pill_right_mid = { line.x + ImGui::GetContentRegionAvail().x, line.y + ImGui::GetTextLineHeight() * 0.5f };
		draw_pill(ImGui::GetWindowDrawList(), pill_right_mid, status.text, status.color);

		ImGui::TextDisabled("Old age");
		ImGui::Spacing();
	}

	void draw_death_bars(const DeathView& v)
	{
		stat_bar("Age", v.age, v.onset, col_ceiling, 0.f, "%.0f / %.0f onset");
		stat_bar("Energy", v.energy, v.max_energy, col_energy, 0.15f, "%.0f / %.0f");
		stat_bar("Integrity", v.integrity, v.max_integrity, col_integrity, 0.15f, "%.0f / %.0f");
		ImGui::Spacing();

		const ImVec4 mult_col = v.cost_mult > 3.f ? k_en_col_bad : (v.cost_mult > 1.01f ? k_en_col_warn : k_en_col_dim);
		const TileSpec to_double = v.rate > 0.f
			? make_tile("age at x2", k_en_col_dim, "%.0f", v.onset + 1.f / v.rate)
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
			"Paid = base * old_age_cost_mult. The extra is linear in ticks past onset, so it only bites if rate * time gets large.");

		if (v.energy_is_nan)
			row("Warning", k_en_col_bad, "energy is not finite");
	}
}

// ── Cell detail: "Death" sub-tab: how far through old age the cell is and what it is costing ──
void OrganismTab::draw_cell_detail_death_tab(const Cell& c)
{
	const DeathView view = make_death_view(c);

	draw_death_header(view);
	draw_death_bars(view);
	draw_death_schedule(view);
	draw_death_cost(view);
}

// ─────────────────────────────────────────────────────────────────────────────
//  Right-hand panel
// ─────────────────────────────────────────────────────────────────────────────
namespace
{
	struct VisibleVitals
	{
		float age[DeathHistory::capacity];
		float energy[DeathHistory::capacity];
		float integrity[DeathHistory::capacity];
		int   count = 0;
	};

	void gather_vitals(const DeathHistory& history, VisibleVitals& out)
	{
		out.count = history.size();
		for (int i = 0; i < out.count; ++i)
		{
			const DeathSample& s = history.at(i);
			out.age[i] = s.age;
			out.energy[i] = s.energy;
			out.integrity[i] = s.integrity;
		}
	}

	void vline(const char* id, const double x, const ImVec4& colour)
	{
		ImPlot::SetNextLineStyle(colour, 1.f);
		ImPlot::PlotInfLines(id, &x, 1);
	}

	// Top plot: the cost multiplier curve. Drawn analytically (Cell::old_age_cost_mult_at), so it covers the
	// whole life even though the vitals history below only starts when the cell was selected.
	void draw_mult_plot(const DeathView& v, const float x_hi, const float height)
	{
		if (!ImPlot::BeginPlot("##death_mult", { -1.f, height }, k_plot_flags))
			return;

		const double top = std::max(static_cast<double>(Cell::old_age_cost_mult_at(static_cast<uint32_t>(x_hi))),
			static_cast<double>(v.cost_mult));
		const double margin = std::max(top - 1.0, 0.1) * 0.06;

		ImPlot::SetupAxes(nullptr, nullptr, ImPlotAxisFlags_NoTickMarks | ImPlotAxisFlags_NoTickLabels, ImPlotAxisFlags_NoTickMarks);
		ImPlot::SetupAxisLimits(ImAxis_X1, 0.0, x_hi, ImGuiCond_Always);
		ImPlot::SetupAxisLimits(ImAxis_Y1, 1.0 - margin, top + margin, ImGuiCond_Always);

		const double xs[3] = { 0.0, v.onset, x_hi };
		const double ys[3] = { 1.0, 1.0, static_cast<double>(Cell::old_age_cost_mult_at(static_cast<uint32_t>(x_hi))) };

		ImPlot::SetNextFillStyle(col_mult, 0.10f);
		ImPlot::PlotShaded("##mult_fill", xs, ys, 3, 1.0);
		ImPlot::SetNextLineStyle(col_mult, 2.f);
		ImPlot::PlotLine("##mult", xs, ys, 3);

		vline("##onset", v.onset, { 1.f, 1.f, 1.f, 0.18f });
		vline("##now", v.age, { 1.f, 1.f, 1.f, 0.30f });

		const double now_x = v.age, now_y = v.cost_mult;
		ImPlot::SetNextMarkerStyle(ImPlotMarker_Circle, 4.f, col_mult, IMPLOT_AUTO, col_mult);
		ImPlot::PlotScatter("##mult_now", &now_x, &now_y, 1);

		if (ImPlot::IsPlotHovered())
		{
			const double mx = std::max(0.0, ImPlot::GetPlotMousePos().x);
			vline("##hover", mx, { 1.f, 1.f, 1.f, 0.40f });

			ImGui::BeginTooltip();
			ImGui::TextDisabled("age %.0f", mx);
			ImGui::TextColored(col_mult, "friction cost  x%.2f", Cell::old_age_cost_mult_at(static_cast<uint32_t>(mx)));
			ImGui::EndTooltip();
		}

		ImPlot::EndPlot();
	}

	// Bottom plot: what the decay does to the cell's reserves, recorded while the cell is selected.
	void draw_vitals_plot(const DeathView& v, const VisibleVitals& data, const float x_hi)
	{
		if (!ImPlot::BeginPlot("##death_vitals", { -1.f, -1.f }, k_plot_flags))
			return;

		ImPlot::SetupAxes(nullptr, nullptr, ImPlotAxisFlags_NoTickMarks, ImPlotAxisFlags_NoTickMarks);
		ImPlot::SetupAxisLimits(ImAxis_X1, 0.0, x_hi, ImGuiCond_Always);
		ImPlot::SetupAxisLimits(ImAxis_Y1, -0.03, 1.08, ImGuiCond_Always);

		if (data.count > 1)
		{
			ImPlot::SetNextFillStyle(col_energy, 0.12f);
			ImPlot::PlotShaded("##energy_fill", data.age, data.energy, data.count, 0.0);
			ImPlot::SetNextLineStyle(col_energy, 2.f);
			ImPlot::PlotLine("##energy", data.age, data.energy, data.count);

			ImPlot::SetNextLineStyle(col_integrity, 2.f);
			ImPlot::PlotLine("##integrity", data.age, data.integrity, data.count);
		}

		vline("##onset", v.onset, { 1.f, 1.f, 1.f, 0.18f });
		vline("##now", v.age, { 1.f, 1.f, 1.f, 0.30f });

		if (data.count > 0 && ImPlot::IsPlotHovered())
		{
			const double mx = ImPlot::GetPlotMousePos().x;
			int nearest = 0;
			double best = 1e30;
			for (int i = 0; i < data.count; ++i)
			{
				const double d = std::abs(static_cast<double>(data.age[i]) - mx);
				if (d < best) { best = d; nearest = i; }
			}
			vline("##hover", data.age[nearest], { 1.f, 1.f, 1.f, 0.40f });

			const float mult = Cell::old_age_cost_mult_at(static_cast<uint32_t>(data.age[nearest]));
			ImGui::BeginTooltip();
			ImGui::TextDisabled("age %.0f  (%.0f fr ago)", data.age[nearest], v.age - data.age[nearest]);
			ImGui::TextColored(col_energy, "energy     %.1f%%", data.energy[nearest] * 100.f);
			ImGui::TextColored(col_integrity, "integrity  %.1f%%", data.integrity[nearest] * 100.f);
			ImGui::TextColored(col_mult, "cost mult  x%.2f", mult);
			ImGui::EndTooltip();
		}

		ImPlot::EndPlot();
	}
}

void OrganismTab::draw_death_panel(const Cell& c)
{
	const DeathView view = make_death_view(c);
	const float x_hi = plot_x_hi(view);

	static VisibleVitals visible;   // static: the buffers are large
	gather_vitals(m_death_history_, visible);

	ImGui::BeginChild("CL_death_plot", { 500.f, -1.f }, true);

	ImGui::TextDisabled("Old age  friction cost multiplier vs age");
	ImGui::TextColored(col_mult, "cost multiplier");
	ImGui::SameLine();
	ImGui::TextDisabled("(whole life; faint line = onset)");

	const float line_height = ImGui::GetTextLineHeight() + ImGui::GetStyle().ItemSpacing.y;
	const float mult_height = std::max(60.f, (ImGui::GetContentRegionAvail().y - line_height) * k_mult_plot_share);

	const TransparentPlotStyleScope plot_style;
	if (ImPlot::BeginAlignedPlots("##death_plots"))
	{
		draw_mult_plot(view, x_hi, mult_height);

		ImGui::TextColored(col_energy, "energy");
		ImGui::SameLine();
		ImGui::TextColored(col_integrity, "integrity");
		ImGui::SameLine();
		ImGui::TextDisabled("(solid = recorded while selected)");

		draw_vitals_plot(view, visible, x_hi);
		ImPlot::EndAlignedPlots();
	}

	ImGui::EndChild();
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
	const float integrity_frac = cell.max_integrity > 0.f ? std::clamp(cell.get_integrity() / cell.max_integrity, 0.f, 1.f) : 0.f;
	m_death_history_.record(cell.id_, { static_cast<float>(cell.internal_clock_), cell.energy_fraction(), integrity_frac });
}