#include "matter_view.h"
#include "body_section.h"
#include <implot.h>

using namespace org_ui;

namespace
{
	constexpr float k_overview_w = 240.f;
	constexpr size_t k_max_samples = 4000;
	constexpr ImVec4 k_col_age = { 0.45f, 0.75f, 1.00f, 1.f };
	constexpr ImVec4 k_col_matter = { 0.70f, 0.70f, 0.74f, 1.f };

	int removal_age() { return CellMatter::max_time_to_live + CellMatter::fade_out_frames; }

	Status matter_status(const CellMatter& m)
	{
		if (m.time_alive > CellMatter::max_time_to_live)        return { "DECAYING", k_en_state_damaged };
		if (m.time_alive < CellMatter::color_transition_frames) return { "FADING TO GREY", k_col_age };
		return { "GROWING", k_en_state_ok };
	}

	void draw_overview(const CellMatter& m, const Body& body, const int id)
	{
		char title[32];
		std::snprintf(title, sizeof title, "Cell matter #%d", id);
		draw_status_header(title, matter_status(m));

		const int age = static_cast<int>(m.time_alive);
		draw_tile_row({ make_tile("Age", k_col_age, "%d", age),
			make_tile("Time left", k_en_col_warn, "%d", std::max(0, removal_age() - age)) });
		draw_tile_row({ make_tile("Mass", k_col_matter, "%.1f", body.get_mass()),
			make_tile("Radius", k_col_matter, "%.1f", body.get_radius()) });
		ImGui::Spacing();
		stat_bar("Lifetime", static_cast<float>(age), static_cast<float>(removal_age()), k_col_age);
	}

	void draw_lifecycle(const CellMatter& m)
	{
		const float age = static_cast<float>(m.time_alive);
		const int ticks = static_cast<int>(m.time_alive);

		section("Progress");
		stat_bar("Colour fade", std::min(age, CellMatter::color_transition_frames), CellMatter::color_transition_frames, k_col_matter);
		stat_bar("Growth", std::min(age, static_cast<float>(CellMatter::max_time_to_live)), CellMatter::max_time_to_live, k_en_col_nutrients);
		stat_bar("Decay", m.decay_progress() * 100.f, 100.f, k_en_state_damaged, 0.f, "%.0f%%");

		section("Timing (ticks)");
		row_right("Until decay", "%d", std::max(0, static_cast<int>(CellMatter::max_time_to_live) - ticks));
		row_right("Until removal", "%d", std::max(0, removal_age() - ticks));

		section("Mass");
		row_right("Start", "%.1f", m.start_mass_);
		row_right("Fully grown", "%.1f", m.desired_mass_);
		row_right("At removal", "%.1f", m.desired_mass_ * CellMatter::decay_end_mass_fraction);
		row_right("Drag coefficient", "%.3f", CellMatter::drag_coefficient);
	}

	void swatch(const char* label, const sf::Color c)
	{
		ImGui::ColorButton(label, { c.r / 255.f, c.g / 255.f, c.b / 255.f, c.a / 255.f },
			ImGuiColorEditFlags_AlphaPreviewHalf);
		ImGui::SameLine();
		ImGui::Text("%s  %d, %d, %d  a %d", label, c.r, c.g, c.b, c.a);
	}

	void draw_appearance(const CellMatter& m)
	{
		section("Current");
		swatch("Inner", m.inner_color());
		swatch("Outer", m.outer_color());
		section("Original cell");
		swatch("Inner##orig", m.original_inner_);
		swatch("Outer##orig", m.original_outer_);
		section("Target grey");
		row("Inner", "%d", static_cast<int>(m.inner_gray_));
		row("Outer", "%d", static_cast<int>(m.outer_gray_));
	}
}

void MatterView::record(const CellMatter& matter, const Body& body, const int id)
{
	const float age = static_cast<float>(matter.time_alive);
	if (id != m_history_id_ || (!m_ages_.empty() && age < m_ages_.back()))
	{
		m_history_id_ = id;
		m_ages_.clear();
		m_masses_.clear();
		m_radii_.clear();
	}
	if (!m_ages_.empty() && age == m_ages_.back())
		return;
	if (m_ages_.size() >= k_max_samples)
	{
		m_ages_.erase(m_ages_.begin());
		m_masses_.erase(m_masses_.begin());
		m_radii_.erase(m_radii_.begin());
	}
	m_ages_.push_back(age);
	m_masses_.push_back(body.get_mass());
	m_radii_.push_back(body.get_radius());
}

void MatterView::draw(const SimSnapshot& snap)
{
	const CellMatter& matter = snap.matter_tracker.matter;
	const Body& body = snap.matter_tracker.body;
	const int id = snap.matter_tracker.selected_id;
	record(matter, body, id);

	ImGui::BeginChild("matter_overview", { k_overview_w, -1.f }, false);
	draw_overview(matter, body, id);
	ImGui::EndChild();

	ImGui::SameLine();
	ImGui::BeginChild("matter_tabs", { -1.f, -1.f }, false);
	if (ImGui::BeginTabBar("##matter_tabs"))
	{
		if (ImGui::BeginTabItem("Lifecycle")) { draw_lifecycle(matter);   ImGui::EndTabItem(); }
		if (ImGui::BeginTabItem("Body")) { draw_body_section(body);       ImGui::EndTabItem(); }
		if (ImGui::BeginTabItem("Appearance")) { draw_appearance(matter); ImGui::EndTabItem(); }
		if (ImGui::BeginTabItem("History"))
		{
			if (ImPlot::BeginPlot("Size by age", { -1.f, -1.f }))
			{
				const int n = static_cast<int>(m_ages_.size());
				ImPlot::SetupAxes("age", "size", ImPlotAxisFlags_AutoFit, ImPlotAxisFlags_AutoFit);
				ImPlot::PlotLine("mass", m_ages_.data(), m_masses_.data(), n);
				ImPlot::PlotLine("radius", m_ages_.data(), m_radii_.data(), n);
				ImPlot::EndPlot();
			}
			ImGui::EndTabItem();
		}
		ImGui::EndTabBar();
	}
	ImGui::EndChild();
}