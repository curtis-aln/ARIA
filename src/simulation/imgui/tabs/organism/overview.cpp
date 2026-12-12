// Organism tab: the overview panel on the left (status, headline numbers, velocity compass, vitals, debug overlays).
#include "organism_tab.h"
#include <managers/cell_manager/organism_tracker/organism_tracker.h>
#include <simulation/context/sim_snapshot.h>

using namespace org_ui;

namespace
{
	constexpr float k_tile_h = 38.f;
	constexpr float k_tile_gap = 4.f;
	constexpr float k_compass_w = 78.f;
	constexpr float k_compass_radius = 30.f;

	constexpr ImVec4 k_col_cells = { 0.35f, 0.75f, 0.95f, 1.f };
	constexpr ImVec4 k_col_springs = { 0.85f, 0.35f, 0.55f, 1.f };
	constexpr ImVec4 k_col_offspring = { 0.55f, 0.85f, 0.45f, 1.f };
	constexpr ImVec4 k_col_food = { 0.95f, 0.75f, 0.25f, 1.f };

	// Organism-wide thresholds for the status pill, as fractions of capacity
	constexpr float k_starving_energy = 0.02f;
	constexpr float k_low_energy = 0.15f;
	constexpr float k_damaged_integrity = 0.40f;

	Status organism_status(const OrganismTracker& organism, const float energy_fraction, const float integrity_fraction)
	{
		if (organism.cell_count > 0 && organism.cells[0].immortal_) return { "IMMORTAL", k_en_state_immortal };
		if (energy_fraction < k_starving_energy)                    return { "STARVING", k_en_state_starving };
		if (integrity_fraction < k_damaged_integrity)               return { "DAMAGED", k_en_state_damaged };
		if (energy_fraction < k_low_energy)                         return { "LOW ENERGY", k_en_col_warn };
		return { "HEALTHY", k_en_state_ok };
	}

	// Four headline tiles in a 2x2 grid, with the velocity compass and speed beside them.
	void draw_tiles_and_compass(const OrganismTracker& organism)
	{
		constexpr float block_h = k_tile_h * 2.f + k_tile_gap;
		const float width = ImGui::GetContentRegionAvail().x;
		const float tile_w = (width - k_compass_w - k_tile_gap * 2.f) * 0.5f;
		const ImVec2 origin = ImGui::GetCursorScreenPos();
		ImDrawList* dl = ImGui::GetWindowDrawList();
		ImGui::Dummy({ width, block_h });

		const TileSpec tiles[4] = {
			make_tile("Cells", k_col_cells, "%d", organism.cell_count),
			make_tile("Springs", k_col_springs, "%d", static_cast<int>(organism.tendon_count)),
			make_tile("Offspring", k_col_offspring, "%d", organism.offspring_count),
			make_tile("Food", k_col_food, "%u", organism.total_food_eaten) };
		for (int i = 0; i < 4; ++i)
		{
			const ImVec2 at = { origin.x + static_cast<float>(i % 2) * (tile_w + k_tile_gap),
				origin.y + static_cast<float>(i / 2) * (k_tile_h + k_tile_gap) };
			draw_tile(dl, at, { tile_w, k_tile_h }, tiles[i].value, tiles[i].label, tiles[i].accent);
		}

		const float compass_x = origin.x + width - k_compass_w * 0.5f;
		draw_compass(dl, { compass_x, origin.y + 31.f }, k_compass_radius, organism.velocity.x, organism.velocity.y, organism.speed);

		char speed_text[16];
		std::snprintf(speed_text, sizeof speed_text, "%.3f", organism.speed);
		dl->AddText({ compass_x - ImGui::CalcTextSize(speed_text).x * 0.5f, origin.y + 63.f }, IM_COL32(178, 184, 199, 255), speed_text);

		if (hover_rect({ origin.x + width - k_compass_w, origin.y }, { origin.x + width, origin.y + block_h }))
			ImGui::SetTooltip("Speed %.4f\nVel X %.3f   Vel Y %.3f", organism.speed, organism.velocity.x, organism.velocity.y);
	}

	void draw_vitals(const OrganismTracker& organism, const float energy_fraction)
	{
		stat_bar("Energy", organism.total_energy, organism.max_energy, fraction_color(energy_fraction), 0.15f);
		stat_bar("Nutrients", organism.total_nutrients, organism.max_nutrients, k_en_col_nutrients);
		stat_bar("Integrity", organism.total_integrity, organism.max_integrity, k_en_col_integrity, 0.15f);
		row_right("Spring work", "%.3f", organism.spring_total_work_done);
	}
}

void OrganismTab::draw_overview(const SimSnapshot& snap, ImGuiContext& ctx, const OrganismTracker& organism)
{
	const float energy_fraction = safe_frac(organism.total_energy, organism.max_energy);
	const float integrity_fraction = safe_frac(organism.total_integrity, organism.max_integrity);

	char title[32];
	std::snprintf(title, sizeof title, "Organism #%d", static_cast<int>(organism.selected_id));
	draw_status_header(title, organism_status(organism, energy_fraction, integrity_fraction));

	draw_tiles_and_compass(organism);
	ImGui::Spacing();
	draw_vitals(organism, energy_fraction);
	draw_debug_overlays(snap, ctx);
}

void OrganismTab::draw_debug_overlays(const SimSnapshot& snap, ImGuiContext& ctx)
{
	ImGui::Spacing();
	if (!ImGui::CollapsingHeader("Debug overlays", ImGuiTreeNodeFlags_DefaultOpen))
		return;

	if (!toggle(snap, ctx, "Debug Mode", &WorldToggles::debug_mode, "D"))
		return;

	const ScopedIndent indent;
	toggle(snap, ctx, "Protozoa Bounding Box", &CellManagerToggles::show_bounding_boxes, "B");
	toggle(snap, ctx, "Cell Bounding Boxes", &CellManagerToggles::show_cell_bounding_boxes);
	toggle(snap, ctx, "Show Nearby", &CellManagerToggles::show_nearby);
}