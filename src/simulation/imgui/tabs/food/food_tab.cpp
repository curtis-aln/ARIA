#include "food_tab.h"
#include <algorithm>
#include <cstdio>
#include <imgui.h>
#include <managers/food_manager/food_manager_settings.h>
#include <simulation/context/sim_command.h>
#include <simulation/context/sim_snapshot.h>
#include <simulation/context/state.h>

namespace
{
	constexpr auto kSection = CommandSection::FoodManagerEvent;
	const ImVec4   kWarnColor{ 1.f, 0.45f, 0.3f, 1.f };
}

void FoodTab::draw(const SimSnapshot& snap, ImGuiContext& ctx)
{
	const float cw = tab_column_width(4);
	const float ch = -1.f;

	draw_spawning(snap, ctx, cw, ch);   ImGui::SameLine();
	draw_growth(snap, ctx, cw, ch);     ImGui::SameLine();
	draw_motion(snap, ctx, cw, ch);     ImGui::SameLine();
	draw_pheromones(snap, ctx, cw, ch);
}

void FoodTab::draw_spawning(const SimSnapshot& snap, ImGuiContext& ctx, const float w, const float h)
{
	const int max_food = static_cast<int>(FoodManagerSettings::max_food);
	const int count = snap.food_manager_stats.food_count;
	const float used = max_food > 0 ? static_cast<float>(count) / static_cast<float>(max_food) : 1.f;

	char readout[48];
	std::snprintf(readout, sizeof(readout), "food %d / %d", count, max_food);

	TabPanel panel("Spawning", w, h, readout, fraction_color(std::clamp(1.f - used, 0.f, 1.f)));

	if (toggle_local(ctx, "random spawn", &FoodToggles::spawn_random_food,
		"Spawn food at random positions."))
	{
		ScopedIndent indent;
		cmd_slider_int(ctx, kSection, "per frame", FoodManagerSettings::food_random_spawn_per_frame,
			0, 10, "%d", CommandType::SetRandomSpawnsPerFrame,
			"How many random spawns are attempted each frame.");
		cmd_slider_float(ctx, kSection, "chance", FoodManagerSettings::food_random_spawn_chance,
			0.f, 1.f, "%.2f", CommandType::SetRandomSpawnChance,
			"Chance that each attempted random spawn actually happens.");
	}

	if (toggle_local(ctx, "mitosis", &FoodToggles::food_mitosis,
		"Food reproduces on its own. Needs the Growth & Death settings to allow it."))
	{
		ScopedIndent indent;
		cmd_slider_float(ctx, kSection, "constant", FoodManagerSettings::spawn_proportionality_constant,
			0.f, 0.01f, "%.5f", CommandType::SetMitosisConstant,
			"Per-food, per-frame reproduction chance, scaled by how empty the world is (log scale).",
			ImGuiSliderFlags_Logarithmic);
		cmd_slider_float(ctx, kSection, "child distance", FoodSettings::food_offspring_spawn_distance,
			0.f, 500.f, "%.0f", CommandType::SetFoodSpawnDist,
			"Offspring appear within this distance of the parent.");
	}

	cmd_slider_int(ctx, kSection, "max food", max_food, 1, 100000, "%d", CommandType::SetMaxFoodCount,
		"Maximum number of food items (log scale).", ImGuiSliderFlags_Logarithmic);
}

void FoodTab::draw_growth([[maybe_unused]] const SimSnapshot& snap, ImGuiContext& ctx, const float w, const float h)
{
	const float init = FoodSettings::initial_nutrients;
	const float fin = FoodSettings::final_nutrients;
	const float thr = FoodSettings::nutrient_reproductive_threshold;
	const int   dev = static_cast<int>(FoodSettings::nutrient_development_time);
	const int   death = static_cast<int>(FoodSettings::death_age);

	TabPanel panel("Growth & Death", w, h);

	// Reproducing costs `start` nutrients, and food that drops below `start` dies. So a parent
	// only survives if  threshold x max >= 2 x start.  Each slider's range is bounded by the
	// other two so that combination can't be dialled in.
	const float init_hi = std::max(1.f, thr * fin * 0.5f);
	const float fin_lo = std::clamp(2.f * init / std::max(thr, 0.01f), 10.f, 300.f);
	const float thr_lo = fin > 1e-3f ? std::clamp(2.f * init / fin, 0.f, 1.f) : 0.f;

	cmd_slider_float(ctx, kSection, "start nutrients", init, 1.f, init_hi, "%.1f", CommandType::SetInitialNutrients,
		"Nutrients a new food starts with, and the cost of reproducing.\n"
		"Max = threshold x max nutrients / 2, so parents survive reproducing.");

	cmd_slider_float(ctx, kSection, "max nutrients", fin, fin_lo, 300.f, "%.0f", CommandType::SetMaxNutrients,
		"Nutrients food grows to.\nMin = 2 x start nutrients / threshold.");

	cmd_slider_int(ctx, kSection, "growth time", dev, 1, std::min(4000, death - 1), "%d frames",
		CommandType::SetDevelopmentTime,
		"Frames to grow from start to max nutrients.\nMax is just under death age.");

	cmd_slider_float(ctx, kSection, "repro threshold", thr, thr_lo, 1.f, "%.2f", CommandType::SetNutrientReproThresh,
		"Fraction of max nutrients needed to reproduce.\nMin = 2 x start nutrients / max nutrients.");

	cmd_slider_int(ctx, kSection, "repro cooldown", static_cast<int>(FoodSettings::repro_cooldown), 0, 1000,
		"%d frames", CommandType::SetReproCooldown, "Frames between reproductions.");

	cmd_slider_int(ctx, kSection, "death age", death, dev + 1, 10000, "%d frames", CommandType::SetFoodDeathAge,
		"Age at which food starts to wither.\nMin is just above growth time.");

	cmd_slider_float(ctx, kSection, "death chance", FoodManagerSettings::death_age_chance,
		0.f, 5.f, "%.2f%%", CommandType::SetFoodDeathChance,
		"Chance per frame that food past its death age withers away.", 0, 100.f);

	// Fallback warnings, only visible if the state is already invalid (e.g. set from elsewhere).
	if (thr * fin < 2.f * init - 1e-3f)
	{
		ImGui::TextColored(kWarnColor, "! parents die when reproducing");
		tip("Threshold x max nutrients must be at least 2 x start nutrients.");
	}
	if (death <= dev)
	{
		ImGui::TextColored(kWarnColor, "! dies before fully grown");
		tip("Death age must be greater than growth time, or food can never reproduce.");
	}
}

void FoodTab::draw_motion([[maybe_unused]] const SimSnapshot& snap, ImGuiContext& ctx, const float w, const float h)
{
	TabPanel panel("Motion", w, h);

	if (toggle_local(ctx, "vibration", &FoodToggles::food_vibration,
		"Jostles food with a random force."))
	{
		ScopedIndent indent;
		cmd_slider_float(ctx, kSection, "strength", FoodManagerSettings::vibration_strength,
			0.f, 400.f, "%.0f", CommandType::SetVibrationStrength, "Maximum random force per axis.");
		cmd_slider_int(ctx, kSection, "every", static_cast<int>(FoodManagerSettings::vibration_frequency),
			1, 250, "%d frames", CommandType::SetVibrationFrequency,
			"Applied whenever the food's age is a multiple of this.");
	}

	if (toggle_local(ctx, "launch offspring", &FoodToggles::food_launch_offspring,
		"Newborns are sometimes given a random velocity."))
	{
		ScopedIndent indent;
		cmd_slider_float(ctx, kSection, "strength", FoodManagerSettings::food_launch_strength,
			0.f, 2000.f, "%.0f", CommandType::SetLaunchStrength, "Maximum launch velocity per axis.");
		cmd_slider_float(ctx, kSection, "chance", FoodManagerSettings::food_launch_chance,
			0.f, 100.f, "%.0f%%", CommandType::SetLaunchChance,
			"Chance that a newborn is launched.", 0, 100.f);
	}

	cmd_slider_float(ctx, kSection, "drag", FoodManagerSettings::kDragLinearCoeff,
		0.f, 0.1f, "%.3f", CommandType::SetDragCoefficient,
		"How strongly the world slows food down. 0 = it glides freely.");

	cmd_slider_float(ctx, kSection, "mass scale", FoodSettings::nutrients_to_mass_scale,
		0.1f, 4.f, "%.2f", CommandType::SetNutrientToRadius, "Food mass = nutrients x this.");
}

void FoodTab::draw_pheromones([[maybe_unused]] const SimSnapshot& snap, ImGuiContext& ctx, const float w, const float h)
{
	TabPanel panel("Pheromones", w, h);

	const bool update = toggle_local(ctx, "update grid", &FoodToggles::update_pheromone_grid,
		"Simulate the pheromone grid (deposit, decay and diffusion).");
	const bool render = toggle_local(ctx, "render grid", &FoodToggles::render_pheromone_grid,
		"Draw the pheromone grid.");

	ImGui::BeginDisabled(!update);
	cmd_slider_int(ctx, kSection, "steps", static_cast<int>(PheromoneGridSettings::substeps),
		1, 5, "%d", CommandType::SetPheromoneUpdatingSteps,
		"Sub-steps per grid update. More is smoother but slower.");
	cmd_slider_float(ctx, kSection, "decay", PheromoneGridSettings::decay_rate,
		0.0001f, 0.01f, "%.4f", CommandType::SetPheromoneDecayRate,
		"How quickly pheromone fades away (log scale).", ImGuiSliderFlags_Logarithmic);
	cmd_slider_float(ctx, kSection, "diffusion", PheromoneGridSettings::diffuse_rate,
		0.f, 1.f, "%.2f", CommandType::SetPheromoneDiffusionRate,
		"How much pheromone spreads into neighbouring grid cells.");
	cmd_slider_float(ctx, kSection, "deposit", PheromoneGridSettings::deposit_amount,
		0.f, 50.f, "%.1f", CommandType::SetPheromoneDepositAmount,
		"Pheromone added to the grid per deposit.");
	cmd_slider_float(ctx, kSection, "max level", PheromoneGridSettings::max_pheromone,
		20.f, 200.f, "%.0f", CommandType::SetPheromoneMaxPheromone,
		"Cap on the pheromone level of a single grid cell.");
	cmd_slider_int(ctx, kSection, "update every", static_cast<int>(FoodManagerSettings::pheromone_update_freq),
		1, 30, "%d frames", CommandType::SetPheromoneUpdateFrequency,
		"Update the grid once every this many frames. Higher is cheaper.");
	ImGui::EndDisabled();

	ImGui::BeginDisabled(!render);
	cmd_slider_int(ctx, kSection, "render every", static_cast<int>(FoodManagerSettings::pheromone_render_freq),
		1, 30, "%d frames", CommandType::SetPheromoneRenderFrequency,
		"Redraw the grid once every this many frames. Higher is cheaper.");
	ImGui::EndDisabled();
}