#pragma once

#include <cstdio>
#include <imgui.h>
#include <implot.h>
#include <span>

#include "ui_scale.h"

// ImPlot helpers shared by every tab that draws a small embedded plot.

// Transparent frame / background / border so the surrounding card shows through.
// Pushes in the constructor, pops in the destructor.
struct TransparentPlotStyleScope
{
	TransparentPlotStyleScope()
	{
		ImPlot::PushStyleColor(ImPlotCol_FrameBg, { 0.f, 0.f, 0.f, 0.f });
		ImPlot::PushStyleColor(ImPlotCol_PlotBg, { 0.f, 0.f, 0.f, 0.f });
		ImPlot::PushStyleColor(ImPlotCol_PlotBorder, { 0.f, 0.f, 0.f, 0.f });
		ImPlot::PushStyleColor(ImPlotCol_AxisGrid, { 1.f, 1.f, 1.f, 0.07f });
		ImPlot::PushStyleColor(ImPlotCol_AxisText, { 0.55f, 0.58f, 0.65f, 1.f });
		ImPlot::PushStyleVar(ImPlotStyleVar_PlotBorderSize, 0.f);
	}
	~TransparentPlotStyleScope()
	{
		ImPlot::PopStyleVar(1);
		ImPlot::PopStyleColor(5);
	}
	TransparentPlotStyleScope(const TransparentPlotStyleScope&) = delete;
	TransparentPlotStyleScope& operator=(const TransparentPlotStyleScope&) = delete;
};

inline constexpr float k_window_combo_w = 76.f;

// Combo box choosing a history window; `selected` indexes `windows` (frames). A window of 0 means "All".
inline void draw_window_combo(int& selected, const std::span<const int> windows)
{
	const auto format = [](const int frames, char(&out)[16])
		{
			if (frames > 0) std::snprintf(out, sizeof out, "%d fr", frames);
			else            std::snprintf(out, sizeof out, "All");
		};

	char current_label[16];
	format(windows[selected], current_label);

	ImGui::SetNextItemWidth(ui::px(k_window_combo_w));
	if (ImGui::BeginCombo("##win", current_label))
	{
		for (int i = 0; i < static_cast<int>(windows.size()); ++i)
		{
			char label[16];
			format(windows[i], label);
			if (ImGui::Selectable(label, i == selected))
				selected = i;
		}
		ImGui::EndCombo();
	}
	ImGui::SetItemTooltip("History window");
}

// ── Shared vocabulary for the small embedded plots ───────────────────────────
inline constexpr ImPlotFlags k_embedded_plot_flags = ImPlotFlags_NoMenus | ImPlotFlags_NoBoxSelect |
ImPlotFlags_NoMouseText | ImPlotFlags_NoLegend | ImPlotFlags_NoInputs;

inline constexpr ImVec4 k_plot_now_colour = { 1.f, 1.f, 1.f, 0.30f };     // "now" marker line
inline constexpr ImVec4 k_plot_hover_colour = { 1.f, 1.f, 1.f, 0.40f };   // guide line under the mouse
inline constexpr ImVec4 k_plot_ref_colour = { 1.f, 1.f, 1.f, 0.18f };     // faint reference lines

[[nodiscard]] inline ImVec4 faded(const ImVec4& colour, const float alpha) { return { colour.x, colour.y, colour.z, alpha }; }

// Vertical line across the whole plot. Call inside BeginPlot / EndPlot.
inline void plot_vline(const char* id, const double x, const ImVec4& colour, const float weight = 1.f)
{
	ImPlot::SetNextLineStyle(colour, weight);
	ImPlot::PlotInfLines(id, &x, 1);
}

// Horizontal reference line between two x values.
inline void plot_hline(const char* id, const double x_lo, const double x_hi, const double y, const ImVec4& colour)
{
	const double xs[2] = { x_lo, x_hi }, ys[2] = { y, y };
	ImPlot::SetNextLineStyle(colour, 1.f);
	ImPlot::PlotLine(id, xs, ys, 2);
}

inline void plot_dot(const char* id, const double x, const double y, const ImVec4& colour, const float size = 4.f)
{
	ImPlot::SetNextMarkerStyle(ImPlotMarker_Circle, size, colour, IMPLOT_AUTO, colour);
	ImPlot::PlotScatter(id, &x, &y, 1);
}

// Index of the sample closest to `x`. Samples must be sorted ascending by x and `count` > 0.
// `get_x(i)` returns the x of sample i, so this works on plain arrays and on ring buffers alike.
template <typename GetX>
[[nodiscard]] int nearest_sorted_index(const int count, const double x, GetX get_x)
{
	int lo = 0, hi = count - 1;
	while (lo < hi)
	{
		const int mid = (lo + hi) / 2;
		if (get_x(mid) < x) lo = mid + 1;
		else                hi = mid;
	}
	if (lo > 0 && x - get_x(lo - 1) < get_x(lo) - x)
		--lo;
	return lo;
}