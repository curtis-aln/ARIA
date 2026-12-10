#include "graphs_tab.h"
#include "stat_row.h"
#include <imgui.h>

void GraphsTab::draw_stats_sidebar(const SimSnapshot& snap, const float width, const float height)
{
    const CellManagerStatistics& cells = snap.cell_manager_stats;
    const WorldStatistics& world = snap.world_stats;
    const int food_count = snap.food_manager_stats.food_count;

    const TabPanel panel("Statistics", width, height);

    // ── Population ────────────────────────────────────────────────────────
    StatRow::section("Population");
    const bool extinction_risk = cells.cell_count <= static_cast<int>(k_extinction_threshold);
    StatRow::draw("Cells", "%d", cells.cell_count);
    StatRow::draw("Food", "%d", food_count);
    StatRow::draw("Matter", "%d", cells.cell_matter_count);
    StatRow::draw("Springs", "%d", cells.tendon_count);
    StatRow::draw("Total", "%d", cells.cell_count + food_count + cells.cell_matter_count + cells.tendon_count);
    StatRow::draw_warn("Ext. risk", extinction_risk, "%s", extinction_risk ? "YES" : "no");
    StatRow::draw("Peak ever", "%d", cells.peak_protozoa_ever);

    // ── Vitals ────────────────────────────────────────────────────────────
    StatRow::section("Vitals");
    StatRow::draw("Avg lifetime", "%.1f fr", cells.average_lifetime);
    StatRow::draw("Longest lifetime", "%d fr", cells.longest_lived_ever);
    StatRow::draw("Births /100f", "%.1f", cells.births_per_hundered_frames);
    StatRow::draw("Deaths /100f", "%.1f", cells.deaths_per_hundered_frames);
    StatRow::draw("Non-repro. deaths /100f", "%.1f", cells.non_repro_deaths_per_hundered_frames);
    StatRow::draw("Infant mortality", "%.1f%%", cells.infant_mortality_rate * 100.f);

    // ── Genetics ──────────────────────────────────────────────────────────
    StatRow::section("Genetics");
    StatRow::draw("Avg generation", "%.2f", cells.average_generation);
    StatRow::draw("Highest gen ever", "%u", cells.highest_generation_ever);
    StatRow::draw("Most offspring", "%d", cells.most_offspring_ever);
    if (world.frames_per_generation < 0.f)   // negative = not measured yet
        StatRow::draw("Frames / gen", "%s", "n/a");
    else
        StatRow::draw("Frames / gen", "%.0f", world.frames_per_generation);
    StatRow::draw("Avg mut strength", "%.4f", cells.average_mutation_strength);

    // ── Morphology ────────────────────────────────────────────────────────
    StatRow::section("Morphology");
    StatRow::draw("Avg cells", "%.2f", cells.average_cells_per_protozoa);
    StatRow::draw("Avg springs", "%.2f", cells.average_tendon_count);
    StatRow::draw("Avg offspring", "%.2f", cells.average_offspring_count);
    StatRow::draw("Avg energy", "%.1f", cells.average_energy);
    StatRow::draw("Energy ratio", "%.3f", cells.energy_efficiency);
}