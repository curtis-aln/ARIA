#pragma once
// A saved organism as plain data: no live ids, no RNG, safe to build on any thread.
#include <array>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <vector>
#include <SFML/System/Vector2.hpp>
#include <entities/genome/cell_genome.h>
#include <entities/genome/tendon_genome.h>
#include <managers/cell_manager/organism_tracker/organism_tracker.h>

struct GeneData { float value = -1.f, sigma = -1.f; };   // negative = not in the file

using CellGenes = std::array<GeneData, CellGenome::gene_count>;
using TendonGenes = std::array<GeneData, TendonGenome::gene_count>;

struct BlueprintCell
{
	sf::Vector2f offset{};          // from the organism's centre
	uint32_t generation = 0;
	uint32_t tendon_generation = 0;
	CellGenes genes{};
	TendonGenes tendon_genes{};     // Cell::tendon_genome
	float radius = 0.f;             // size when saved, used to tighten the layout on spawn
};

struct BlueprintSpring
{
	int a = 0, b = 0;               // indices into cells
	uint32_t generation = 0;
	TendonGenes genes{};
};

struct OrganismBlueprint
{
	std::vector<BlueprintCell> cells;
	std::vector<BlueprintSpring> springs;
};

// Render thread only: armed by the Save / Load tab, used by the next world click.
struct Placement { inline static std::shared_ptr<const OrganismBlueprint> pending; };

OrganismBlueprint make_blueprint(const ProtozoaTracker& tracker);
bool save_blueprint(const OrganismBlueprint& blueprint, const std::filesystem::path& path);
std::optional<OrganismBlueprint> load_blueprint(const std::filesystem::path& path);