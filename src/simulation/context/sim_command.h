#pragma once

#include "toggles/sim_toggles.h"
#include "toggles/world_toggles.h"
#include "toggles/cell_manager_toggles.h"
#include "toggles/food_manager_toggles.h"

#include "../imgui/misc/appearance.h"

#include <mutex>
#include <queue>

#include <SFML/Graphics/Color.hpp>
#include <SFML/System/Vector2.hpp>

#include <environment/env_zone.h>
#include <vector> 
#include <type_traits>
#include <utility>

#include <memory>     

#include <string>         

struct OrganismBlueprint;        


enum class CommandSection
{
	SimulationEvent,  // Events related to simulation settings and controls
	WorldEvent,       // Events related to world settings and controls
	CellManagerEvent, // Events related to cell management (protozoa)
	FoodManagerEvent  // Events related to food management
};

enum class CommandType
{
	// SIMULATION EVENT  ──────────────────────────────────────────────────
	SetUpdatingFrameRate,    // Sets the frame rate for the updating thread
	SetRenderingFrameRate,   // Sets the frame rate for the rendering thread
	SetMouseMode,            // The mouse mode (add, remove, attract, repel)
	SetZoomLevel,           // the zoom level slider
	SetToSimulationTab,
	SetToGraphsTab,
	SetToOrganismTab,
	SetToTaggedTab,
	SetToGridTab,
	SetToOVecDebugTab,

	// WORLD EVENT  ──────────────────────────────────────────────────
	SetWorldToggle,         // sets the world toggles
	ResetSimulation,         // resets the simulation to its initial state

	SetInfluenceRadius,      // set the influence radius of the mouse tool
	SetMouseIntensity,       // set the intensity of the mouse tool

	SetCellGridResolution,   // apply new cell grid resolution
	SetFoodGridResolution,

	SetWorldRadius,          // world resize stub
	SetSubIterations,

	SetBackgroundPreset,   // apply a preset by index (int_val)
	SetCustomBackground,   // apply a custom gradient (color_val_a/b)

	SelectAtPoint,
	DeselectCell,
	TogglePause,
	StepOnce,
	KeyShortcut,

	AddZone, UpdateZone, RemoveZone, ClearZones,

	// CELL MANAGER EVENT  ──────────────────────────────────────────────────
	SetCellToggle,
	ClearAllProtozoa,       // clears all protozoa from the simulation

	SetMinSpeed,               // set the minimum speed of protozoa
	SetDeltaMinSpeed,          // set the delta minimum speed of protozoa

	SetMass,              // set radius of selected cell
	SetAmplitude,           // set amplitude of selected cell
	SetFrequency,           // set frequency of selected cell
	SetOffset,              // set offset of selected cell
	SetVerticalShift,       // set vertical shift of selected cell
	

	MutateProtozoa,         // mutate a specific protozoa (payload identifies protozoa and mutation parameters)
	AddCell,                // add a new cell to the selected protozoa
	RemoveCell,             // remove a cell from the selected protozoa
	AddTendon,              // add a tendon between two cells of the selected protozoa
	RemoveTendon,           // remove a tendon between two cells of the selected protozoa
	InjectProtozoa,         // inject a protozoa with Nutrients
	MakeImmortal,           // make the selected protozoa immortal (no death by age)
	ForceReproduce,         // force the selected protozoa to reproduce
	KillProtozoa,           // kill the selected protozoa (remove it from the simulation)
	CloneProtozoa,          // spawn a clone of the selected protozoa

	SetEasyNaturalBirthRatio, // set the easy natural birth ratio of the cell manager

	SetHighlightedCell,
	SpawnOrganism,    
	SaveWorld, LoadWorld,     



	// Tendons
	SetTendonConst,         // set the tendon constant of a specific tendon
	SetDampingConst,        // set the damping constant of a specific tendon
	SetTendonAmplitude,     // set the tendon amplitude of a specific tendon
	SetTendonFrequency,     // set the tendon frequency of a specific tendon
	SetTendonOffset,        // set the tendon offset of a specific tendon
	SetTendonVerticalShift, // set the tendon vertical shift of a specific tendon

	SetTendonBreakingForce, // set the tendon breaking force of a specific tendon
	SetTendonBreakingLength,   // set the tendon breaking length of a specific tendon
	SetTendonDamageThreshold,  // set the tendon damage threshold of a specific tendon
	SetTendonWorkConst,        // set the tendon work constant of a specific tendon

	SetImpulseDamageThreshold, // set the impulse damage threshold of the cell manager
	SetImpulseDamageMultiplier,    // set the impulse damage multiplier of the cell manager
	SetMaxImpulseDamage,          // set the maximum impulse damage of the cell manager

	SetCellMatterLifetime,        // set the lifetime of cell matter
	SetCellMatterDragCoefficient, // set the drag coefficient of cell matter
	SetCellMatterSpawnChance, // set the spawn chance of cell matter
	ClearCellMatter, // clear all cell matter from the simulation

	SetTendonGene,
	SetCellGene,

	// FOOD MANAGER EVENT  ──────────────────────────────────────────────────
	SetFoodToggle,
	ClearAllFood, // clears all food from the simulation

	SetRandomSpawnsPerFrame,
	SetRandomSpawnChance,
	SetMitosisConstant,

	SetPheromoneUpdatingSteps,
	SetPheromoneDecayRate,
	SetPheromoneDiffusionRate,
	SetPheromoneDepositAmount,
	SetPheromoneMaxPheromone,

	SetPheromoneUpdateFrequency,
	SetPheromoneRenderFrequency,

	SetMaxNutrients,
	SetFoodNutrientsDevelopmentTime,
	SetFoodFriction,
	SetFoodReproductiveCooldown,
	SetFoodDeathAge,
	SetFoodDeathChance,
	SetFoodReproductiveThreshold,

	SetVibrationStrength,
	SetVibrationFrequency,

	SetLaunchStrength,
	SetLaunchChance,

	SetMaxFoodCount,
	SetNutrientReproThresh,
	SetDevelopmentTime,
	SetReproCooldown,
	SetFoodSpawnDist,
	SetNutrientToRadius,

	SetDragCoefficient,
	SetInitialNutrients,
};

// Parameters for the MutateProtozoa command
struct MutateParams
{
	float mut_strength = 0.3f;
};

// Only one of these is meaningful per command — think of it like a union but without the hassle
struct SimCommand
{
	CommandSection section;
	CommandType  type; // identifies which of the following fields to read

	MutateParams mutate{};

	EnvZone zone{};

	std::shared_ptr<const OrganismBlueprint> blueprint{};
	std::string path{};



	float        float_val = 0;
	int          int_val = 0;
	int cell_tendon_idx = -1;   // absolute cell/tendon id; -1 = "the cell clicked in the world"
	bool         bool_val = false;

	sf::Color    color_val_a{};
	sf::Color    color_val_b{};

	sf::Vector2f position{};
};


// Commands the render thread handles itself (routed by type, so senders don't change)
inline bool is_render_command(CommandType t)
{
	switch (t)
	{
	case CommandType::SetRenderingFrameRate: case CommandType::SetZoomLevel:
	case CommandType::SetBackgroundPreset:   case CommandType::SetCustomBackground:
	case CommandType::SetToSimulationTab:    case CommandType::SetToGraphsTab:
	case CommandType::SetToOrganismTab:      case CommandType::SetToTaggedTab:
	case CommandType::SetToGridTab:          case CommandType::SetToOVecDebugTab:
		return true;
	default: return false;
	}
}

struct UiContext
{
	SimulationToggles& sim_toggles;      // render-owned, applied directly
	CellManagerToggles& cell_toggles;
	WorldToggles& world_toggles;
	FoodToggles& food_toggles;


	std::mutex& cmd_mutex;
	std::queue<SimCommand>& commands;    // -> sim thread

	std::vector<SimCommand>& render_commands;  // -> render thread, no lock
	Appearance& appearance;                    // render-owned UI look

	void push(SimCommand cmd)
	{
		if (is_render_command(cmd.type)) { render_commands.push_back(std::move(cmd)); return; }
		std::lock_guard<std::mutex> lock(cmd_mutex);
		commands.push(std::move(cmd));
	}
};

// Toggle structs must contain only bools: one command per changed byte
template <class T>
void set_toggle_byte(T& t, int idx, bool v)
{
	static_assert(std::is_trivially_copyable_v<T>);
	if (static_cast<unsigned>(idx) < sizeof(T))
		reinterpret_cast<unsigned char*>(&t)[idx] = v;
}

template <class T>
void push_toggle_diffs(UiContext& ctx, const T& edited, const T& original, CommandSection s, CommandType type)
{
	const auto* a = reinterpret_cast<const unsigned char*>(&edited);
	const auto* b = reinterpret_cast<const unsigned char*>(&original);
	for (int i = 0; i < static_cast<int>(sizeof(T)); ++i)
		if (a[i] != b[i])
		{
			SimCommand c{ .section = s, .type = type };
			c.int_val = i;
			c.bool_val = a[i] != 0;
			ctx.push(c);
		}
}