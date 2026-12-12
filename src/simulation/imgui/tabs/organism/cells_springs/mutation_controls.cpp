// Organism tab: the action column beside the Cells & Springs detail (mutate, add / remove parts, immortality, kill, clone).
#include "../organism_tab.h"
#include <cmath>
#include <managers/cell_manager/organism_tracker/organism_tracker.h>
#include <simulation/context/sim_snapshot.h>

using namespace org_ui;

namespace
{
	constexpr CommandSection k_section = CommandSection::CellManagerEvent;
	constexpr ImVec4 k_mode_active_color = { 0.4f, 0.4f, 0.4f, 1.f };
	constexpr ImVec4 k_danger_color = { 0.55f, 0.08f, 0.08f, 1.f };
	constexpr float  k_mode_button_h = 20.f;

	void draw_mutation_section(ImGuiContext& ctx, float& strength)
	{
		section("Mutation");
		ImGui::SetNextItemWidth(-1.f);
		ImGui::SliderFloat("##mutation_strength", &strength, 0.f, 1.f, "Strength = %.3f");
		ImGui::Spacing();
		if (ImGui::Button("Apply Mutation", { -1.f, 0.f }))
		{
			SimCommand cmd{ .section = k_section, .type = CommandType::MutateProtozoa };
			cmd.mutate = { .mut_strength = strength };
			ctx.push(cmd);
		}
	}

	// Add / remove buttons in two columns, then the choice of whether they act on the selection or on everything.
	void draw_structure_section(ImGuiContext& ctx, const int structure_mode)
	{
		section("Structure");

		const float column_w = std::floor((ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x) * 0.5f);
		const ImVec2 size = { column_w, 0.f };
		ITab::command_button(ctx, k_section, CommandType::AddCell, "Add Cell", size);
		ImGui::SameLine();
		ITab::command_button(ctx, k_section, CommandType::AddTendon, "Add Spring", size);
		ITab::command_button(ctx, k_section, CommandType::RemoveCell, "Remove Cell", size);
		ImGui::SameLine();
		ITab::command_button(ctx, k_section, CommandType::RemoveTendon, "Remove Spring", size);

		ImGui::Spacing();
		ImGui::Separator();

		static constexpr ITab::ModeOption<int> modes[] = { { "For Selected", 0 },{ "For All", 1 } };
		ITab::mode_button_row(ctx, k_section, CommandType::SetMouseMode, &SimCommand::int_val, modes,
			structure_mode, k_mode_active_color, k_mode_button_h);
	}

	void draw_organism_actions(ImGuiContext& ctx, const bool immortal_now)
	{
		bool immortal = immortal_now;
		if (ImGui::Checkbox("Immortal", &immortal))
		{
			SimCommand cmd{ .section = k_section, .type = CommandType::MakeImmortal };
			cmd.bool_val = immortal;
			ctx.push(cmd);
		}

		ImGui::Spacing();
		ITab::command_button(ctx, k_section, CommandType::ForceReproduce, "Force Reproduce");

		ImGui::Spacing();
		{
			const ScopedButtonTint danger(k_danger_color);
			ITab::command_button(ctx, k_section, CommandType::KillProtozoa, "Force Die");
		}
		ITab::command_button(ctx, k_section, CommandType::CloneProtozoa, "Clone nearby");
	}
}

void OrganismTab::draw_mutation_controls(const SimSnapshot& snap, ImGuiContext& ctx, const OrganismTracker& organism)
{
	ImGui::BeginChild("Mutation Controls", { -1.f, -1.f }, true);

	draw_mutation_section(ctx, m_mutation_strength_);
	draw_structure_section(ctx, snap.world_stats.structure_mode);
	draw_organism_actions(ctx, organism.cell_count > 0 && organism.cells[0].immortal_);

	ImGui::EndChild();
}