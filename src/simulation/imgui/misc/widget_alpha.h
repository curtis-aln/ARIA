#pragma once
#include <algorithm>
#include <imgui.h>
#include <implot.h>

// Scales the alpha of widget background colours. Text, check marks and slider grabs stay opaque.
class WidgetAlphaScope
{
	int m_n_ = 0;
	int m_plot_n_ = 0;

public:
	explicit WidgetAlphaScope(float a)
	{
		a = std::clamp(a, 0.15f, 1.f);
		if (a >= 1.f) return;

		static constexpr ImGuiCol k_cols[] = {
			ImGuiCol_FrameBg, ImGuiCol_FrameBgHovered, ImGuiCol_FrameBgActive,
			ImGuiCol_Button, ImGuiCol_ButtonHovered, ImGuiCol_ButtonActive,
			ImGuiCol_Header, ImGuiCol_HeaderHovered, ImGuiCol_HeaderActive,
			ImGuiCol_Tab, ImGuiCol_TabHovered, ImGuiCol_TabSelected,
			ImGuiCol_TabDimmed, ImGuiCol_TabDimmedSelected,
			ImGuiCol_ScrollbarBg, ImGuiCol_TableHeaderBg };
		for (const ImGuiCol c : k_cols)
		{
			ImVec4 v = ImGui::GetStyleColorVec4(c);
			v.w *= a;
			ImGui::PushStyleColor(c, v);
			++m_n_;
		}

		static constexpr ImPlotCol k_plot_cols[] = { ImPlotCol_FrameBg, ImPlotCol_PlotBg };
		const ImPlotStyle& ps = ImPlot::GetStyle();
		for (const ImPlotCol c : k_plot_cols)
		{
			ImVec4 v = ps.Colors[c];
			if (v.w < 0.f) continue;   // IMPLOT_AUTO
			v.w *= a;
			ImPlot::PushStyleColor(c, v);
			++m_plot_n_;
		}
	}

	~WidgetAlphaScope()
	{
		if (m_plot_n_) ImPlot::PopStyleColor(m_plot_n_);
		if (m_n_)      ImGui::PopStyleColor(m_n_);
	}

	WidgetAlphaScope(const WidgetAlphaScope&) = delete;
	WidgetAlphaScope& operator=(const WidgetAlphaScope&) = delete;
};