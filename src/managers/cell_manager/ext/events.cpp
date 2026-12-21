#include "../cell_manager.h"
#include <algorithm>
#include <cstdint>
#include <entities/body/body.h>
#include <entities/cell/cell.h>
#include <entities/cell/cell_settings.h>
#include <entities/matter/CellMatter.h>
#include <entities/matter/matter_settings.h>
#include <entities/spring/tendon.h>
#include <iostream>
#include <managers/cell_manager/cell_manager_settings.h>
#include <ostream>
#include <SFML/System/Vector2.hpp>
#include <simulation/context/sim_command.h>
#include <unordered_map>
#include <Utils/o_vec/o_vector.hpp>
#include <Utils/random/random.h>
#include <Utils/spatial_grid/fixed_span.h>
#include <Utils/spatial_grid/simple_spatial_grid.h>

#include <simulation/context/thread_role.h>

#include <persistence/organism_blueprint.h>

template<typename T>
void CellManager::gather_objects_in_radius(FixedSpan<cell_idx, uint16_t>& indexes, const o_vector<T>& objects, const sf::Vector2f& position, const float radius)
{
	indexes.clear();

	for (T* object : objects)
	{
		Body* body = bodies_->at(object->body_id_);
		const sf::Vector2f pos = body->get_pos();
		float dist_sq = (pos - position).lengthSquared();

		if (dist_sq < radius * radius)
			indexes.add(object->id_);
	}
}

void CellManager::remove_cells_in_radius(const sf::Vector2f& position, const float radius)
{
	gather_objects_in_radius(selected_cells_indexes_, all_cells_, position, radius);
	gather_objects_in_radius(selected_matter_indexes_, all_cell_matter_, position, radius);

	for (int i = 0; i < selected_cells_indexes_.count; ++i)
		remove_cell(selected_cells_indexes_[i]);
	for (int i = 0; i < selected_matter_indexes_.count; ++i)
		remove_cell_matter(selected_matter_indexes_[i]);

	check_for_dangling_tendons();
}

void CellManager::check_for_dangling_tendons()
{
	// backwards by index: safe with o_vector's swap-remove. Also dropped the per-call cout.
	for (int i = all_tendons_.occupied_count - 1; i >= 0; --i)
	{
		Tendon* tendon = all_tendons_.at(all_tendons_.occupied_list[i]);
		if (!all_cells_.is_obj_active(tendon->cell_A_id) || !all_cells_.is_obj_active(tendon->cell_B_id))
			all_tendons_.remove(tendon->id_);
	}
}

void CellManager::influence_cell_velocities_in_radii(const sf::Vector2f& position, const float radius, const float intensity)
{
	/* This function changes the velocity of cells and cell matter in a given radius */
	gather_objects_in_radius(selected_cells_indexes_, all_cells_, position, radius);
	gather_objects_in_radius(selected_matter_indexes_, all_cell_matter_, position, radius);

	for (int i = 0; i < selected_cells_indexes_.count; ++i)
	{
		Cell* cell = all_cells_.at(selected_cells_indexes_[i]);
		Body* body = bodies_->at(cell->body_id_);
		const sf::Vector2f pos = body->get_pos();

		sf::Vector2f direction = (position - pos).normalized();
		body->apply_force(direction * intensity);
	}

	for (int i = 0; i < selected_matter_indexes_.count; ++i)
	{
		CellMatter* matter = all_cell_matter_.at(selected_matter_indexes_[i]);
		Body* body = bodies_->at(matter->body_id_);
		const sf::Vector2f pos = body->get_pos();

		sf::Vector2f direction = (position - pos).normalized();
		body->apply_force(direction * (float)intensity);
	}
}

void CellManager::handle_cell_manager_event(SimCommand& cmd)
{
	ARIA_ASSERT_ROLE(Sim);

	const auto in_range = [](auto& vec, int id)
		{
			return id >= 0 && id < static_cast<int>(vec.raw_object_store_.size()) && vec.is_obj_active(id);
		};
	const auto target_cell = [&]() -> Cell*
		{
			const int id = cmd.cell_tendon_idx >= 0 ? cmd.cell_tendon_idx
				: (is_protozoa_selected() ? protozoa_tracker_.original_selected_cell_id : -1);
			return in_range(all_cells_, id) ? all_cells_.at(id) : nullptr;
		};
	const auto target_tendon = [&]() -> Tendon*
		{
			return in_range(all_tendons_, cmd.cell_tendon_idx) ? all_tendons_.at(cmd.cell_tendon_idx) : nullptr;
		};
	const auto set_cell_gene = [&](const size_t gene)
		{
			Cell* cell = target_cell();
			if (!cell || gene >= CellGenome::gene_count)
				return;
			cell->set_phenotypes({ { gene, cmd.float_val } });
			cell->apply_initial_mass_to_body(bodies_->at(cell->body_id_));   // Mass gene drives the body, harmless for the others
		};
	const auto set_tendon_gene = [&](const size_t gene)
		{
			Tendon* tendon = target_tendon();
			if (!tendon || gene >= TendonGenome::gene_count)
				return;
			tendon->genome.set_phenotypes({ { gene, cmd.float_val } });
		};

	switch (cmd.type)
	{
	case CommandType::SetCellToggle:
		set_toggle_byte(toggles_, cmd.int_val, cmd.bool_val);
		break;


		// Tendon Natual Selection Modifier
	case CommandType::SetTendonBreakingForce:
		Tendon::spring_break_force = cmd.float_val;
		break;
	case CommandType::SetTendonBreakingLength:
		Tendon::spring_break_length_factor = cmd.float_val;
		break;
	case CommandType::SetTendonDamageThreshold:
		Tendon::spring_damage_threshold = cmd.float_val;
		break;
	case CommandType::SetTendonWorkConst:
		Tendon::spring_work_const = cmd.float_val;
		break;

	case CommandType::SetMinSpeed:
		statistics_.min_speed = cmd.float_val;
		break;

	case CommandType::MutateProtozoa:
		mutate_selected_protozoa();
		break;

	case CommandType::InjectProtozoa:
		inject_selected_protozoa(cmd.bool_val, cmd.float_val);
		break;

	case CommandType::KillProtozoa:
		kill_selected_protozoa();
		break;

	case CommandType::ForceReproduce:
		force_reproduce_selected_protozoa();
		break;

	case CommandType::CloneProtozoa:
		clone_selected_protozoa();
		break;

	case CommandType::SetImpulseDamageMultiplier:
		CellManagerSettings::impulse_damage_multiplier = cmd.float_val;
		break;

	case CommandType::SetImpulseDamageThreshold:
		CellManagerSettings::impulse_damage_thresh = cmd.float_val;
		break;

	case CommandType::SetMaxImpulseDamage:
		CellManagerSettings::max_single_hit_integrity_fraction = cmd.float_val;
		break;

	case CommandType::SetCellMatterLifetime:
		CellMatterSettings::max_time_to_live = cmd.int_val;
		break;

	case CommandType::SetCellMatterDragCoefficient:
		CellMatterSettings::drag_coefficient = cmd.int_val;
		break;

	case CommandType::SetCellMatterSpawnChance:
		CellMatterSettings::spawn_chance = cmd.float_val;
		break;

	case CommandType::ClearCellMatter:
		clear_cell_matter();
		break;

	case CommandType::SetCellGene:
		set_cell_gene(static_cast<size_t>(cmd.int_val));
		break;

	case  CommandType::SetEasyNaturalBirthRatio:
		CellManagerSettings::easy_natural_birth_ratio = cmd.float_val;
		break;

	case CommandType::SetDeltaMinSpeed:
		CellManagerSettings::delta_min_speed = cmd.float_val;
		break;

	case CommandType::SpawnOrganism:
		if (cmd.blueprint && !spawn_organism(*cmd.blueprint, cmd.position))
			std::cerr << "[WARN]: no room to spawn organism\n";
		break;


	case CommandType::SetMass:
		if (Cell* cell = target_cell())
			bodies_->at(cell->body_id_)->set_mass(cmd.float_val);
		break;

	case CommandType::AddCell:
		if (Cell* cell = target_cell()) create_weak_offspring(cell->id_);
		break;
	case CommandType::RemoveCell:
		if (Cell* cell = target_cell()) remove_cell(cell->id_);
		break;
	case CommandType::MakeImmortal:
		if (Cell* cell = target_cell()) cell->immortal_ = true;
		break;

	case CommandType::SetTendonGene:
		set_tendon_gene(static_cast<size_t>(cmd.int_val));
		break;

	case CommandType::SetAmplitude:     set_cell_gene(CellGenome::Amplitude);     break;
	case CommandType::SetFrequency:     set_cell_gene(CellGenome::Frequency);     break;
	case CommandType::SetOffset:        set_cell_gene(CellGenome::Offset);        break;
	case CommandType::SetVerticalShift: set_cell_gene(CellGenome::VerticalShift); break;

	case CommandType::SetTendonAmplitude:     set_tendon_gene(TendonGenome::Amplitude);     break;
	case CommandType::SetTendonFrequency:     set_tendon_gene(TendonGenome::Frequency);     break;
	case CommandType::SetTendonOffset:        set_tendon_gene(TendonGenome::Offset);        break;
	case CommandType::SetTendonVerticalShift: set_tendon_gene(TendonGenome::VerticalShift); break;
	case CommandType::SetTendonConst:         set_tendon_gene(TendonGenome::SpringConst);   break;
	case CommandType::SetDampingConst:        set_tendon_gene(TendonGenome::Damping);       break;

	}
}

void CellManager::mutate_selected_protozoa()
{
	if (protozoa_tracker_.selected_id == -1 || protozoa_tracker_.is_active == false)
		return;

	for (Cell& fake_cell : protozoa_tracker_.cells)
	{
		Cell* cell = all_cells_.at(fake_cell.id_);
		Body* body = bodies_->at(cell->body_id_);
		cell->mutate();
		cell->apply_initial_mass_to_body(body);
	}
}

bool CellManager::is_protozoa_selected()
{
	return protozoa_tracker_.selected_id != -1 && protozoa_tracker_.is_active;
}

void CellManager::inject_selected_protozoa(bool is_energy, float amount)
{
	if (is_protozoa_selected() == false)
		return;

	const float per_cell = amount / protozoa_tracker_.cells.size();

	for (Cell& fake_cell : protozoa_tracker_.cells)
	{
		Cell* cell = all_cells_.at(fake_cell.id_);

		if (is_energy)
			cell->change_energy(per_cell);
		else
			cell->nutrients_ += per_cell;
	}
}

void CellManager::kill_selected_protozoa()
{
	// every cell and tendon in the current selected protozoa is removed from the world
	if (protozoa_tracker_.selected_id == -1 || protozoa_tracker_.is_active == false)
		return;

	for (Cell& cell : protozoa_tracker_.cells)
	{
		remove_cell(cell.id_);
	}

	for (Tendon& spring : protozoa_tracker_.springs)
		if (all_tendons_.is_obj_active(spring.id_))
			all_tendons_.remove(spring.id_);
}

void CellManager::force_reproduce_selected_protozoa()
{
	// every cell in the current selected protozoa is forced to reproduce by making their nutrients, energy, and integrity reach
	// their minimum reproduction thresholds
	if (protozoa_tracker_.selected_id == -1 || protozoa_tracker_.is_active == false)
		return;

	for (Cell& fake_cell : protozoa_tracker_.cells)
	{
		Cell* cell = all_cells_.at(fake_cell.id_);
		cell->nutrients_ = std::max(cell->nutrients_, cell->get<CellGenome::BirthNutrientsThresh>() * cell->max_nutrients);

		cell->set_energy(std::max(cell->get_energy(), cell->get<CellGenome::BirthEnergyThresh>() * cell->max_energy));
		cell->set_integrity(std::max(cell->get_integrity(), cell->get<CellGenome::BirthIntegrityThresh>() * cell->max_integrity));

		cell->repro_timer_ = std::max(cell->repro_timer_, uint16_t(cell->repro_cooldown));
		cell->force_reproduce();
	}
}


void CellManager::clone_selected_protozoa()
{
	if (protozoa_tracker_.selected_id == -1 || protozoa_tracker_.is_active == false)
		return;

	sf::Vector2f parent_center = protozoa_tracker_.position;
	sf::Vector2f child_spawn_pos = Random::rand_position_in_circle(parent_center, 100.f);
	float child_spawn_rad = 60.f;

	// maps the parent's absolute cell id -> the corresponding clone's absolute cell id
	std::unordered_map<int32_t, int32_t> old_to_new_cell_id;
	old_to_new_cell_id.reserve(protozoa_tracker_.cells.size());

	for (Cell& cell : protozoa_tracker_.cells)
	{

		CellBodyPair cpair = create_cell({ 0, 0 }, false);

		if (!cpair.is_valid)
		{
			std::cerr << "[ERROR]: Failed to create cell during protozoa cloning. Max cells reached.\n";
			return;
		}

		const Body* parent_body = bodies_->at(cell.body_id_);

		Cell* new_cell = all_cells_.at(cpair.cell_id);
		Body* new_body = bodies_->at(cpair.body_id);

		new_cell->copy(cell);
		new_body->copy(parent_body);
		new_body->set_pos(Random::rand_position_in_circle(child_spawn_pos, child_spawn_rad));

		old_to_new_cell_id[cell.id_] = cpair.cell_id;
	}

	for (Tendon& spring : protozoa_tracker_.springs)
	{
		auto it_a = old_to_new_cell_id.find(spring.cell_A_id);
		auto it_b = old_to_new_cell_id.find(spring.cell_B_id);

		if (it_a == old_to_new_cell_id.end() || it_b == old_to_new_cell_id.end())
		{
			std::cerr << "[ERROR]: Tendon references a cell not present in the cloned set.\n";
			continue;
		}

		int32_t spring_id = create_tendon(it_a->second, it_b->second);

		if (spring_id == -1)
		{
			std::cerr << "[ERROR]: Failed to create tendon during protozoa cloning. Max springs reached.\n";
			return;
		}

		Tendon* new_spring = all_tendons_.at(spring_id);

		new_spring->genome.copy(spring.genome);
	}
}

void CellManager::drag_selected_cell_to_point(const sf::Vector2f& target_position, const float move_fraction)
{
	if (protozoa_tracker_.selected_id == -1)
		return;

	// using acceleration to move the cell rather than setting the position directly, to avoid breaking the physics simulation and the tendons it is connected to

	Cell* cell = all_cells_.at(protozoa_tracker_.selected_id);
	Body* body = bodies_->at(cell->body_id_);

	const sf::Vector2f body_pos = body->get_pos();

	const sf::Vector2f diff = target_position - body_pos;

	body->set_pos(body_pos +diff * move_fraction); // apply a small force towards the mouse position
}

