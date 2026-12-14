#include "debug_tab.h"
#include <entities/matter/matter_settings.h>
#include <imgui.h>
#include <managers/cell_manager/cell_manager_settings.h>
#include <simulation/context/sim_command.h>
#include <simulation/context/sim_snapshot.h>
#include <world/world_settings.h>

#include "../../../settings/settings.h"
#include "../../../../Utils/Graphics/microscope/post_fx.h"
#include <Utils/cell_look/cell_look.h>
#include <Utils/Graphics/microscope/imaging_fx.h>

namespace
{
	constexpr auto kSection = CommandSection::CellManagerEvent;
}

void DebugTab::draw(const SimSnapshot& snap, UiContext& ctx)
{
	const float cw = tab_column_width(4);
	const float ch = -1.f;

	draw_damage_panel(snap, ctx, cw, ch);     ImGui::SameLine();
	draw_energy_panel(snap, ctx, cw, ch);     ImGui::SameLine();
	draw_cognition_panel(snap, ctx, cw, ch);  ImGui::SameLine();
	draw_background_panel(cw, ch);
}

// ── Damage & death ────────────────────────────────────────────────────────────
void DebugTab::draw_damage_panel(const SimSnapshot& snap, UiContext& ctx, const float w, const float h)
{
	TabPanel panel("Damage & Death", w, h);
	const auto& cms = snap.cell_manager_stats;

	ImGui::SeparatorText("Speed");
	const bool min_speed_tax = toggle(snap, ctx, "min speed tax", &CellManagerToggles::min_speed_tax);
	tip("Cells moving slower than the minimum speed are taxed.");
	if (min_speed_tax)
	{
		ScopedIndent indent;
		cmd_slider_float(ctx, kSection, "", cms.min_speed, 0.f, 10.f, "Min Speed %.4f",
			CommandType::SetMinSpeed, "Speed below which a cell is taxed.");
		cmd_slider_float(ctx, kSection, "", CellManagerSettings::delta_min_speed, 0.f, 100.f, "Delta Min Speed %.1f e-6",
			CommandType::SetDeltaMinSpeed, "How much the minimum speed changes per update (shown in millionths).",
			0, 1e6f);
	}

	ImGui::SeparatorText("Collisions");
	const bool impulse_damage = toggle(snap, ctx, "impulse damage", &CellManagerToggles::collision_integrity_damage_);
	tip("Hard collisions damage a cell's integrity.");
	if (impulse_damage)
	{
		ScopedIndent indent;
		cmd_slider_float(ctx, kSection, "", CellManagerSettings::impulse_damage_thresh, 0.f, 100.f, "threshold %.2f",
			CommandType::SetImpulseDamageThreshold, "Collisions with an impulse below this do no damage.");
		cmd_slider_float(ctx, kSection, "", CellManagerSettings::impulse_damage_multiplier, 0.f, 0.02f, "multiplier %.4f",
			CommandType::SetImpulseDamageMultiplier, "Integrity lost per unit of impulse above the threshold.");
		cmd_slider_float(ctx, kSection, "", CellManagerSettings::max_single_hit_integrity_fraction, 0.f, 1.f, "max single hit %.2f",
			CommandType::SetMaxImpulseDamage, "Most integrity a single collision can remove, as a fraction of full integrity.");
	}

	ImGui::SeparatorText("Springs");
	const bool stress_damage = toggle(snap, ctx, "spring stress damage", &CellManagerToggles::tendon_stress_integrity_damage);
	tip("Springs under heavy tension damage the cell's integrity.");
	if (stress_damage)
	{
		ScopedIndent indent;
		cmd_slider_float(ctx, kSection, "", cms.tendon_damage_threshold, 0.f, 1000.f, "Damage Threshold %.2f",
			CommandType::SetTendonDamageThreshold, "Tension above which a spring starts to take damage.");
	}

	const bool too_long = toggle(snap, ctx, "spring too long breakage", &CellManagerToggles::tendon_too_long_breakage);
	tip("Springs snap when stretched too far.");
	if (too_long)
	{
		ScopedIndent indent;
		cmd_slider_float(ctx, kSection, "", cms.tendon_breaking_length, 0.f, 2.f, "breaking Length %.2f",
			CommandType::SetTendonBreakingLength, "How far a spring can stretch, relative to its rest length, before it snaps.");
	}

	const bool too_much_force = toggle(snap, ctx, "spring too much force breakage", &CellManagerToggles::tendon_too_much_force_breakage);
	tip("Springs snap when the force on them is too high.");
	if (too_much_force)
	{
		ScopedIndent indent;
		cmd_slider_float(ctx, kSection, "", cms.tendon_breaking_force, 0.f, 1000.f, "breaking Force %.2f",
			CommandType::SetTendonBreakingForce, "How much force a spring can withstand before it snaps.");
	}

	ImGui::SeparatorText("Age");
	toggle(snap, ctx, "old age death", &CellManagerToggles::old_age_death);
	tip("Cells die once they reach their maximum age.");
	// Max age slider, not wired up yet:
	//   cmd_slider_int(ctx, kSection, "", CellManagerSettings::max_time_to_live, 0, 30000, "max age %d",
	//       CommandType::<SetMaxAge>, "Age at which a cell dies of old age.");
}

// ── Energy & population ───────────────────────────────────────────────────────
void DebugTab::draw_energy_panel(const SimSnapshot& snap, UiContext& ctx, const float w, const float h)
{
	TabPanel panel("Energy & Population", w, h);

	ImGui::SeparatorText("Energy Tax");
	toggle(snap, ctx, "work done energy", &CellManagerToggles::work_done_energy);
	tip("Cells spend energy for the work their springs do.");
	toggle(snap, ctx, "friction energy loss", &CellManagerToggles::friction_energy_loss);
	tip("Cells lose energy to friction as they move.");

	ImGui::SeparatorText("Cell Matter");
	draw_cell_matter_settings(snap, ctx);

	ImGui::SeparatorText("Population");
	const bool easy_repro = toggle(snap, ctx, "easy reproduction", &CellManagerToggles::easy_reproduction);
	tip("Relaxes the conditions for natural births, which helps populations recover.");
	if (easy_repro)
	{
		ScopedIndent indent;
		cmd_slider_float(ctx, kSection, "", CellManagerSettings::easy_natural_birth_ratio, 0.f, 1.f, "threshold %.2f",
			CommandType::SetEasyNaturalBirthRatio, "Birth threshold used by easy reproduction. Lower values make births easier.");
	}

	toggle(snap, ctx, "prune cells", &CellManagerToggles::prune_cells);
	tip("Remove cells that are no longer useful, such as damaged or stray ones.");
}

// ── Cognition ─────────────────────────────────────────────────────────────────
void DebugTab::draw_cognition_panel([[maybe_unused]] const SimSnapshot& snap, [[maybe_unused]] UiContext& ctx,
	const float w, const float h)
{
	TabPanel panel("Cognition", w, h);

	// Cognition settings go here. Same helpers as the other panels:
	//   const bool on = toggle(snap, ctx, "label", &CellManagerToggles::field);  tip("...");
	//   cmd_slider_float(ctx, kSection, "", live, lo, hi, "name %.2f", CommandType::SetX, "tooltip");
	ImGui::TextDisabled("No cognition settings yet.");

	draw_cell_look_ui();
}

// ── Background / post fx ──────────────────────────────────────────────────────
void DebugTab::draw_background_panel(const float w, const float h)
{
	TabPanel panel("Background", w, h);
	draw_post_fx_ui();
	draw_lens_ui();
	draw_imaging_ui();
}

void DebugTab::draw_cell_matter_settings(const SimSnapshot& snap, UiContext& ctx)
{
	const bool enabled = toggle(snap, ctx, "cell matter", &CellManagerToggles::enable_cell_matter);
	tip("When a cell dies it leaves cell matter behind: a drifting remnant that other cells can feed on.");

	// Outside the if, so leftover matter can still be cleared after the feature is turned off
	if (ImGui::Button("Clear cell matter", { -1.f, 0.f }))
		ctx.push({ .section = kSection, .type = CommandType::ClearCellMatter });
	tip("Removes all cell matter currently in the world.");

	if (!enabled)
		return;

	ScopedIndent indent;
	cmd_slider_int(ctx, kSection, "", CellMatterSettings::max_time_to_live, 0, 120000, "lifetime %d",
		CommandType::SetCellMatterLifetime, "How many ticks a piece of cell matter lasts before it decays away.");
	cmd_slider_float(ctx, kSection, "", CellMatterSettings::drag_coefficient, 0.f, 1.f, "drag coefficient %.2f",
		CommandType::SetCellMatterDragCoefficient, "How strongly the world slows cell matter down. 0 = it glides freely, 1 = it stops almost immediately.");
	cmd_slider_float(ctx, kSection, "", CellMatterSettings::spawn_chance, 0.f, 1.f, "spawn chance %.2f",
		CommandType::SetCellMatterSpawnChance, "Chance that a dying cell leaves cell matter behind. 0 = never, 1 = always.");
}