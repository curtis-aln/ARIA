// Cell detail view: left-hand tabbed stats panel (Cell / Body / Growth / Death) plus the plot panel the open tab owns.
#include "../organism_tab.h"
#include <algorithm>
#include <entities/body/body.h>
#include <entities/cell/cell.h>
#include <entities/cell/cell_settings.h>
#include <entities/genome/cell_genome.h>
#include <imgui.h>
#include <simulation/context/sim_command.h>

using namespace org_ui;

namespace
{
	void draw_digestion(const Cell& c)
	{
		section("Digestion");
		if (CellSettings::digestive_time <= 0.f)
		{
			ImGui::TextDisabled("disabled (digestive_time = 0)");
			return;
		}

		const float remaining = std::max(0.f, CellSettings::digestive_time - static_cast<float>(c.time_since_last_ate_));
		char label[32];
		if (remaining > 0.f) std::snprintf(label, sizeof label, "%.0f ticks left", remaining);
		else                 std::snprintf(label, sizeof label, "%s", c.can_eat() ? "Ready" : "Full");
		colored_bar(1.f - remaining / CellSettings::digestive_time, remaining > 0.f ? k_en_col_warn : k_en_col_good, label);
	}
}

void OrganismTab::draw_cell_detail(UiContext& ctx, const Cell& c, const Body& body)
{
	const CellDetailTab open_tab = draw_cell_detail_stats(ctx, c, body);
	ImGui::SameLine();

	switch (open_tab)
	{
	case CellDetailTab::Growth: draw_growth_panel(c, body);           break;
	case CellDetailTab::Death:  draw_death_panel(c);                  break;
	default:                    draw_cell_friction_panel(ctx, c);     break;
	}
}

CellDetailTab OrganismTab::draw_cell_detail_stats(UiContext& ctx, const Cell& c, const Body& body)
{
	CellDetailTab open_tab = CellDetailTab::Cell;

	ImGui::BeginChild("CL_stat", spring_cell_box_size, true);
	if (ImGui::BeginTabBar("##cell_detail_tabs"))
	{
		if (ImGui::BeginTabItem("Cell"))
		{
			open_tab = CellDetailTab::Cell;
			draw_cell_detail_cell_tab(c);
			ImGui::EndTabItem();
		}
		if (ImGui::BeginTabItem("Body"))
		{
			open_tab = CellDetailTab::Body;
			draw_cell_detail_body_tab(ctx, c, body);
			ImGui::EndTabItem();
		}
		if (ImGui::BeginTabItem("Growth"))
		{
			open_tab = CellDetailTab::Growth;
			draw_cell_detail_growth_tab(c, body);
			ImGui::EndTabItem();
		}
		if (ImGui::BeginTabItem("Death"))
		{
			open_tab = CellDetailTab::Death;
			draw_cell_detail_death_tab(c);
			ImGui::EndTabItem();
		}
		ImGui::EndTabBar();
	}
	ImGui::EndChild();
	return open_tab;
}

void OrganismTab::draw_cell_friction_panel(UiContext& ctx, const Cell& c)
{
	using G = CellGenome;
	draw_wave_panel(ctx, "CL_wave",
		"Friction  amplitude * sin(frequency * t + phase) + shift",
		static_cast<double>(c.internal_clock_), c.body_id_, "Friction", c.calculate_sin_output(), friction_wave_col,
		wave_param<G::Amplitude>(c, "Amplitude = %.3f", CommandType::SetAmplitude),
		wave_param<G::Frequency>(c, "Frequency = %.5f", CommandType::SetFrequency),
		wave_param<G::Offset>(c, "Phase     = %.3f", CommandType::SetOffset),
		wave_param<G::VerticalShift>(c, "Shift     = %.3f", CommandType::SetVerticalShift),
		c.phase_);
}

// ── "Cell" sub-tab: biology / genetics ──────────────────────────────────────
void OrganismTab::draw_cell_detail_cell_tab(const Cell& c)
{
	if (c.immortal_)
		ImGui::TextColored(k_en_state_immortal, "Immortal");

	row("Cell id", "%u (generation %u)", c.id_, c.generation());
	row("Age", "%u ticks", c.internal_clock_);
	row("Ate", "%u (%u ticks ago)", static_cast<unsigned>(c.total_food_eaten_), static_cast<unsigned>(c.time_since_last_ate_));
	row("Offspring", "%u", static_cast<unsigned>(c.offspring_count));

	section("Damage");
	row("Spring", "%.2f", c.cumulative_tendon_damage_);
	row("Collision", "%.2f", c.cumulative_collision_damage_);
	row("Energy delta", "%+.2f", c.delta_energy);
	row("Integrity delta", "%+.2f", c.delta_integrity);

	// Stored ids are absolute; show the relative cell number the list uses as well.
	section("Spring links");
	const uint32_t link_count = c.tendon_links_.size_;
	for (uint32_t i = 0; i < link_count; ++i)
	{
		const uint32_t abs_id = c.tendon_links_.connected_tendon_ids_[i];
		const int rel = relative_cell_index(abs_id);
		if (rel >= 0) ImGui::BulletText("Cell %d  (abs %u)", rel, abs_id);
		else          ImGui::BulletText("abs %u", abs_id);
	}
	if (link_count == 0)
		ImGui::TextDisabled("none");

	draw_digestion(c);
}

// ── "Body" sub-tab: spatial / physical ──────────────────────────────────────
void OrganismTab::draw_cell_detail_body_tab(UiContext& ctx, const Cell& c, const Body& body)
{
	const sf::Vector2f pos = body.get_pos();

	row("Body id", "%u", c.body_id_);
	row("Position", "(%.0f, %.0f)", pos.x, pos.y);
	row("Speed", "%.3f", body.get_vel().length());
	row("InitialMass", "%.3f", body.get_mass());
	row("Radius", "%.1f", body.get_radius());
	row("Impulse", "%.3f", body.impulse_);
	row("Nearby", "%d", body.nearby_ids_size_);

	ImGui::Spacing();
	const Range& mass_limits = c.limits<CellGenome::InitialMass>();
	cmd_slider_float(ctx, CommandSection::CellManagerEvent, "", body.get_mass(),
		mass_limits.min, mass_limits.max, "InitialMass = %.1f", CommandType::SetMass);
}