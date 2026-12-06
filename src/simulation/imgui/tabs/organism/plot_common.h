#pragma once

#include <cstdio>
#include <imgui.h>
#include <implot.h>
#include <span>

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

// Combo box choosing a history window; `selected` indexes `windows` (frames). A window of 0 means "All".
inline void draw_window_combo(int& selected, const std::span<const int> windows)
{
	const auto format = [](const int frames, char (&out)[16])
		{
			if (frames > 0) std::snprintf(out, sizeof out, "%d fr", frames);
			else            std::snprintf(out, sizeof out, "All");
		};

	char current_label[16];
	format(windows[selected], current_label);

	ImGui::SetNextItemWidth(76.f);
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
