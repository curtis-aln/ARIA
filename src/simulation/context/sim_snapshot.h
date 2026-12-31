#pragma once

#include "render_data.h"
#include "spatial_grid_data.h"

#include "toggles/food_manager_toggles.h"
#include "toggles/cell_manager_toggles.h"

#include "toggles/world_toggles.h"
#include "stats/cell_manager_stats.h"
#include "stats/food_manager_stats.h"
#include "stats/simulation_stats.h"
#include "stats/world_stats.h"

#include "simulation/imgui/tabs/graphs/population_history.h"
#include "../../managers/cell_manager/organism_tracker/organism_tracker.h"

#include "../../managers/food_manager/food_tracker.h"
#include "../../managers/cell_manager/cell_matter_tracker.h"

#include <environment/env_zone.h>


enum class SelectionKind : uint8_t { None, Organism, Food, Matter };

struct SimSnapshot
{
	CellManagerToggles cell_toggles;  
    WorldToggles world_toggles;
    FoodToggles  food_toggles;

    // Statistics
    SimulationStatistics sim_stats;
    WorldStatistics world_stats;
	CellManagerStatistics cell_manager_stats;
	FoodManagerStatistics food_manager_stats;

    RenderData render;

    EnvState env{};

    SpatialGridData food_grid{};
    SpatialGridData cell_grid{};
    SpatialGridData newborn_grid{};
    PopulationHistory history;

    ProtozoaTracker protozoa_tracker{};

    FoodTracker   food_tracker{};
    MatterTracker matter_tracker{};

    sf::Vector2f world_center{};
    float        world_radius = 0.f;

	SimSnapshot() = default;

    SimSnapshot(int cell_render_reserve)
    {
	    render.inner_colors.reserve(cell_render_reserve);
	    render.outer_colors.reserve(cell_render_reserve);
	    render.positions.reserve(cell_render_reserve);
	    render.radii.reserve(cell_render_reserve);
    }
};


inline SelectionKind selection_kind(const SimSnapshot& s)
{
    if (s.protozoa_tracker.selected_id != -1) return SelectionKind::Organism;
    if (s.food_tracker.is_active)             return SelectionKind::Food;
    if (s.matter_tracker.is_active)           return SelectionKind::Matter;
    return SelectionKind::None;
}