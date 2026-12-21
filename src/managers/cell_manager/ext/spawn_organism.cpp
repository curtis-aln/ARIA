#include "../cell_manager.h"
#include <persistence/organism_blueprint.h>
#include <algorithm>

namespace
{
	template <typename Genome, size_t N>
	void apply_genes(Genome& genome, const std::array<GeneData, N>& genes, const uint32_t generation)
	{
		constexpr Range sigma = GeneSettings::mutation_strength_range;
		for (size_t i = 0; i < N; ++i)
		{
			if (genes[i].value < 0.f)
				continue;   // not in the file: keep the random value
			genome.set_gene(i, std::min(genes[i].value, 1.f), std::clamp(genes[i].sigma, sigma.min, sigma.max));
		}
		genome.set_generation(generation);
	}
}

// All or nothing: refuses if the organism would not fit under the cell limit.
bool CellManager::spawn_organism(const OrganismBlueprint& bp, const sf::Vector2f position)
{
	if (bp.cells.empty()
		|| all_cells_.size() + bp.cells.size() > max_cells
		|| all_tendons_.size() + bp.springs.size() > max_cells)
		return false;

	std::vector<uint32_t> ids;
	ids.reserve(bp.cells.size());
	float new_radii = 0.f, saved_radii = 0.f;

	for (const BlueprintCell& src : bp.cells)
	{
		const CellBodyPair pair = create_cell(position, true);
		if (!pair.is_valid)
			return false;
		Cell* cell = all_cells_.at(pair.cell_id);
		Body* body = bodies_->at(pair.body_id);

		apply_genes(*cell, src.genes, src.generation);
		cell->tendon_genome.randomize();
		apply_genes(cell->tendon_genome, src.tendon_genes, src.tendon_generation);

		cell->apply_initial_mass_to_body(body);
		cell->set_init_mass_curve_ceiling();
		cell->set_max_energy_nut_integrity(body->get_mass());
		cell->phase_ = 0.f;
		cell->seek_newborn_links_ = false;

		ids.push_back(pair.cell_id);
		new_radii += body->get_radius();
		saved_radii += src.radius;
	}

	// newborn cells are smaller than the saved adults, so pull the layout in to match
	const float scale = saved_radii > 0.f ? std::min(1.f, new_radii / saved_radii) : 1.f;
	for (size_t i = 0; i < ids.size(); ++i)
		bodies_->at(all_cells_.at(ids[i])->body_id_)->set_pos(position + bp.cells[i].offset * scale);

	for (const BlueprintSpring& src : bp.springs)
	{
		const int32_t id = create_tendon(ids[src.a], ids[src.b]);
		if (id >= 0)
			apply_genes(all_tendons_.at(id)->genome, src.genes, src.generation);
	}
	return true;
}