// Spring (tendon) detail view: left-hand stats and tuning panel, wave panel on the right.
#include "../organism_tab.h"
#include <algorithm>

using namespace org_ui;

namespace
{
	using G = TendonGenome;

	void draw_spring_state(const Tendon& s)
	{
		float ratio_min, ratio_max;
		wave_range(s.genome.get<G::Amplitude>(), s.genome.get<G::VerticalShift>(), 0.f, 1.f, ratio_min, ratio_max);

		section("State");
		row("Age", "%u ticks", s.internal_clock_);
		row("Length", "%.1f (rest %.1f)", s.current_length, s.rest_length);
		row("Stretch", "%+.2f", s.current_length - s.rest_length);
		row("Rest range", "%.1f - %.1f", ratio_min * s.maximum_extension, ratio_max * s.maximum_extension);
		row("Mutation", "%.4f", s.genome.mean_mutation_strength());
	}

	void draw_spring_forces(const Tendon& s)
	{
		section("Forces");
		row("Spring", "%.2f", s.spring_force);
		row("Damping", "%.2f", s.damping_force);
		row("Total", "%.2f", s.spring_force + s.damping_force);
	}

	void draw_spring_bars(const Tendon& s)
	{
		ImGui::Spacing();
		stat_bar("Stress", s.stress * 100.f, 100.f, k_col_schedule, 0.f, "%.0f%%");
		stat_bar("Length", s.current_length, s.spring_break_length_factor * s.maximum_extension, k_col_schedule, 0.f, "%.0f / %.0f");
	}

	void draw_spring_tuning(UiContext& ctx, const Tendon& s)
	{
		const Range spring_limits = s.genome.limits<G::SpringConst>();
		const Range damping_limits = s.genome.limits<G::Damping>();

		section("Physical");
		ITab::cmd_slider_float(ctx, CommandSection::CellManagerEvent, "", s.genome.get<G::SpringConst>(),
			spring_limits.min, spring_limits.max, "Tendon constant = %.3f", CommandType::SetTendonConst);
		ITab::cmd_slider_float(ctx, CommandSection::CellManagerEvent, "", s.genome.get<G::Damping>(),
			damping_limits.min, damping_limits.max, "Damping         = %.3f", CommandType::SetDampingConst);
	}
}

void OrganismTab::draw_spring_detail(UiContext& ctx, const Tendon& s, const int spring_rel)
{
	ImGui::BeginChild("SL_stat", spring_cell_box_size, true);

	ImGui::TextDisabled("Tendon %d", spring_rel);
	const IndexLabel from(relative_cell_index(s.cell_A_id)), to(relative_cell_index(s.cell_B_id));
	ImGui::Text("Cell %s -> Cell %s", from.text, to.text);

	section("Absolute ids");
	row("Tendon", "%u", static_cast<unsigned>(s.id_));
	row("Cell A", "%u", static_cast<unsigned>(s.cell_A_id));
	row("Cell B", "%u", static_cast<unsigned>(s.cell_B_id));

	draw_spring_state(s);
	draw_spring_forces(s);
	draw_spring_bars(s);
	draw_spring_tuning(ctx, s);

	ImGui::EndChild();
	ImGui::SameLine();

	draw_wave_panel(ctx, "SL_wave",
		"Extension  amplitude * sin(frequency * t + phase) + shift  [0, 1]",
		static_cast<double>(s.internal_clock_), s.id_, "Extension",
		std::clamp(s.extension_ratio, 0.f, 1.f), extension_wave_col,
		wave_param<G::Amplitude>(s.genome, "Amplitude = %.3f", CommandType::SetTendonAmplitude),
		wave_param<G::Frequency>(s.genome, "Frequency = %.5f", CommandType::SetTendonFrequency),
		wave_param<G::Offset>(s.genome, "Phase     = %.3f", CommandType::SetTendonOffset),
		wave_param<G::VerticalShift>(s.genome, "Shift     = %.3f", CommandType::SetTendonVerticalShift),
		s.phase_);
}