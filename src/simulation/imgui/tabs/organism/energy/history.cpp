// Energy tab: History card (NRG / NUT / INT as % of organism max, min-max band of per-cell energy).
#include "../organism_tab.h"
#include <algorithm>
#include <cmath>

using namespace org_ui;

namespace
{
	// ── Series toggles ───────────────────────────────────────────────────────
	// The four checkboxes above the plot. Indices match OrganismTab::m_show_series_.
	enum SeriesToggle { ToggleEnergy, ToggleNutrients, ToggleIntegrity, ToggleCells, ToggleCount };

	const char* const k_toggle_names[ToggleCount] = { "NRG", "NUT", "INT", "Cells" };
	const char* const k_toggle_tips[ToggleCount] = { "Organism energy", "Organism nutrients", "Organism integrity",
		"Min-max band of per-cell energy, with the mean" };
	constexpr ImVec4  k_toggle_colors[ToggleCount] = {
		k_en_col_energy_line, k_en_col_nutrients, k_en_col_integrity, k_en_col_cell_band };

	void draw_series_toggles(bool(&show)[ToggleCount])
	{
		ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, { 2.f, 1.f });
		for (int i = 0; i < ToggleCount; ++i)
		{
			if (i > 0)
				ImGui::SameLine();
			ImGui::PushID(i);
			ImGui::PushStyleColor(ImGuiCol_CheckMark, k_toggle_colors[i]);
			ImGui::PushStyleColor(ImGuiCol_Text, k_toggle_colors[i]);
			ImGui::Checkbox(k_toggle_names[i], &show[i]);
			ImGui::PopStyleColor(2);
			ImGui::SetItemTooltip("%s", k_toggle_tips[i]);
			ImGui::PopID();
		}
		ImGui::PopStyleVar();
	}

	// ── Reading the history in place ─────────────────────────────────────────
	// One recorded series as ImPlot sees it: sample `first + i` of the history. Nothing is copied.
	struct SeriesRef
	{
		const EnergyHistory* history;
		int                   first;
		EnergyHistory::Series series;
	};

	ImPlotPoint series_point(const int i, void* user)
	{
		const auto& ref = *static_cast<const SeriesRef*>(user);
		const EnergySample& sample = ref.history->at(ref.first + i);
		return { sample.tick, sample.v[ref.series] };
	}

	// Index of the oldest sample inside the window that ends at the newest sample (ticks only ever increase).
	int first_visible_index(const EnergyHistory& history, const float window_ticks)
	{
		const float oldest_visible = history.newest().tick - window_ticks;
		int lo = 0, hi = history.size() - 1;
		while (lo < hi)
		{
			const int mid = (lo + hi) / 2;
			if (history.at(mid).tick < oldest_visible) lo = mid + 1;
			else                                       hi = mid;
		}
		return lo;
	}

	struct XRange { double lo, hi; };

	// The window ends at the newest sample. With no data yet show an empty 20-tick span, and never go narrower than that.
	XRange compute_x_range(const EnergyHistory& history, const int first, const float window_ticks)
	{
		constexpr double min_span = 20.0;
		if (history.empty())
			return { 0.0, min_span };

		const double newest = history.newest().tick;
		const double lo = std::max(static_cast<double>(history.at(first).tick), newest - window_ticks);
		return { lo, std::max(newest, lo + min_span) };
	}

	// Snaps to the sample nearest the mouse, draws a guide line, and shows every series' value.
	// Must be called inside an active BeginPlot / EndPlot pair.
	void draw_hover_readout(const EnergyHistory& history, const int first)
	{
		const int nearest = first + nearest_sorted_index(history.size() - first, ImPlot::GetPlotMousePos().x,
			[&](const int i) { return static_cast<double>(history.at(first + i).tick); });
		const EnergySample& sample = history.at(nearest);
		plot_vline("##hover", sample.tick, k_plot_hover_colour);

		const auto percent = [&](const EnergyHistory::Series series) { return sample.v[series] * 100.f; };

		ImGui::BeginTooltip();
		ImGui::TextDisabled("%.0f fr ago", static_cast<double>(history.newest().tick - sample.tick));
		ImGui::TextColored(k_en_col_energy_line, "NRG %.0f%%", percent(EnergyHistory::Energy));
		ImGui::TextColored(k_en_col_nutrients, "NUT %.0f%%", percent(EnergyHistory::Nutrients));
		ImGui::TextColored(k_en_col_integrity, "INT %.0f%%", percent(EnergyHistory::Integrity));
		ImGui::TextColored(k_en_col_cell_band, "Cells %.0f-%.0f%%  (avg %.0f%%)",
			percent(EnergyHistory::CellMin), percent(EnergyHistory::CellMax), percent(EnergyHistory::CellMean));
		ImGui::EndTooltip();
	}

	// ── The plot ─────────────────────────────────────────────────────────────
	// All series are fractions of organism capacity, so the y axis is fixed at 0..100%.
	void draw_history_plot(const EnergyHistory& history, const int first, const XRange& x_range,
		const float energy_repro_threshold, const bool(&show)[ToggleCount])
	{
		if (!ImPlot::BeginPlot("##en_hist", { -1.f, -1.f }, k_embedded_plot_flags))
			return;

		static const double y_tick_positions[] = { 0.0, 0.25, 0.5, 0.75, 1.0 };
		static const char* const y_tick_labels[] = { "0", "25%", "50%", "75%", "100%" };
		ImPlot::SetupAxes(nullptr, nullptr, ImPlotAxisFlags_NoTickMarks, ImPlotAxisFlags_NoTickMarks);
		ImPlot::SetupAxisLimits(ImAxis_X1, x_range.lo, x_range.hi, ImGuiCond_Always);
		ImPlot::SetupAxisLimits(ImAxis_Y1, -0.03, 1.05, ImGuiCond_Always);
		ImPlot::SetupAxisTicks(ImAxis_Y1, y_tick_positions, 5, y_tick_labels);

		if (energy_repro_threshold > 0.f)
			plot_hline("##thr", x_range.lo, x_range.hi, energy_repro_threshold, k_plot_now_colour);

		const int count = history.size() - first;
		if (count > 1)   // lines need at least two points; drawn back to front so energy ends up on top
		{
			SeriesRef energy{ &history, first, EnergyHistory::Energy };
			SeriesRef nutrients{ &history, first, EnergyHistory::Nutrients };
			SeriesRef integrity{ &history, first, EnergyHistory::Integrity };
			SeriesRef cell_min{ &history, first, EnergyHistory::CellMin };
			SeriesRef cell_mean{ &history, first, EnergyHistory::CellMean };
			SeriesRef cell_max{ &history, first, EnergyHistory::CellMax };

			if (show[ToggleCells])
			{
				ImPlot::SetNextFillStyle(k_en_col_cell_band, 0.15f);
				ImPlot::PlotShadedG("##band", series_point, &cell_min, series_point, &cell_max, count);
				ImPlot::SetNextLineStyle(faded(k_en_col_cell_band, 0.45f), 1.f);
				ImPlot::PlotLineG("##cmean", series_point, &cell_mean, count);
			}
			if (show[ToggleIntegrity])
			{
				ImPlot::SetNextLineStyle(k_en_col_integrity, 1.5f);
				ImPlot::PlotLineG("##i", series_point, &integrity, count);
			}
			if (show[ToggleNutrients])
			{
				ImPlot::SetNextLineStyle(k_en_col_nutrients, 1.5f);
				ImPlot::PlotLineG("##n", series_point, &nutrients, count);
			}
			if (show[ToggleEnergy])
			{
				ImPlot::SetNextLineStyle(k_en_col_energy_line, 2.f);
				ImPlot::PlotLineG("##e", series_point, &energy, count);
			}
		}

		if (count > 0 && ImPlot::IsPlotHovered())
			draw_hover_readout(history, first);

		ImPlot::EndPlot();
	}
}

// ─────────────────────────────────────────────────────────────────────────────
//  History card: NRG / NUT / INT as % of organism max, min-max band of per-cell energy
// ─────────────────────────────────────────────────────────────────────────────
void OrganismTab::draw_energy_history(const EnergyStats& stats, const float card_width)
{
	if (begin_card("EN_hist", card_width))
	{
		draw_series_toggles(m_show_series_);
		ImGui::SameLine();
		draw_window_combo(m_energy_window_, k_energy_windows);

		const float window_ticks = static_cast<float>(k_energy_windows[m_energy_window_]);
		const int first = m_energy_history_.empty() ? 0 : first_visible_index(m_energy_history_, window_ticks);

		const TransparentPlotStyleScope plot_style;
		draw_history_plot(m_energy_history_, first, compute_x_range(m_energy_history_, first, window_ticks),
			stats.repro_threshold_fraction[EnergyHistory::Energy], m_show_series_);
	}
	ImGui::EndChild();
}