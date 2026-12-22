#include "../cell_manager.h"
#include <cmath>
#include <cstdint>
#include <entities/body/body.h>
#include <entities/cell/cell.h>
#include <entities/matter/CellMatter.h>
#include <entities/spring/tendon.h>
#include <iostream>
#include <managers/cell_manager/cell_manager_settings.h>
#include <SFML/System/Vector2.hpp>
#include <Utils/random/random.h>
#include <Utils/spatial_grid/simple_spatial_grid.h>
#include <vector>


// ─────────────────────────────────────────────────────────────────────────────
//  collect_reproduction_requests
//
//  Scans cells for two kinds of pending reproductive events and queues them
//  for deferred processing (applied at end of update, not mid-iteration).
//
//  BIRTH REQUEST (cell.reproduce == true):
//    Cell has enough energy and wants an offspring. We clear the flag and
//    queue a BirthRequest. apply_birth_requests() handles it next.
//
//  CONNECTION REQUEST (cell.tendon_to_copy_index >= 0):
//    Both this cell and its tendon-partner now have valid offspring indexes,
//    meaning two new cells exist and need wiring together with a tendon.
//    We queue a ConnectionRequest and reset all three reproductive fields.
//
// ─────────────────────────────────────────────────────────────────────────────
void CellManager::collect_reproduction_requests()
{
	for (Cell* cell : all_cells_)
	{
		if (cell->should_reproduce())
		{
			cell_birth_requests.push_back({ cell->id_ });
		}
	}
}


// ─────────────────────────────────────────────────────────────────────────────
//  apply_birth_requests
//
//  Processes all queued BirthRequests: spawns an offspring cell for each
//  parent and links them with a weak temporary tendon to keep them close
//  while waiting for the permanent tendon from apply_connection_requests().
//
//  The temporary tendon is nearly slack (tiny spring_const, no oscillation,
//  heavy damping) — it just prevents the offspring from drifting out of
//  range before the real tendon is created.
// ─────────────────────────────────────────────────────────────────────────────
void CellManager::apply_reproduction_requests()
{
	for (const BirthRequest& req : cell_birth_requests)
	{
		if (toggles_.prune_cells)
			check_prune_cells();

		if (toggles_.easy_reproduction && Random::rand01_float() < CellManagerSettings::easy_natural_birth_ratio)   // new ImGui toggle, add it to CellManagerToggles
			easy_reproduce(req);
		else
			normal_reproduce(req);
	}

	cell_birth_requests.clear();
}

void CellManager::check_prune_cells()
{
	/* if we have reached the maximum number of cells, we need to prune some random cells in the simulation */
	int diff = CellManagerSettings::max_cells - all_cells_.size();
	if (diff > 0)
		return;

	for (int i = 0; i < abs(diff); i++)
	{
		// choosing a random index from the active obj's vector
		int random_index = Random::rand_val_in_vector(all_cells_.occupied_list);
		all_cells_.at(random_index)->kill();
	}

}


void CellManager::easy_reproduce(const BirthRequest& req)
{
	// if the parent cell has died, we cannot reproduce it
	if (!all_cells_.is_obj_active(req.parent_cell_id))
		return;

	if (!can_protozoa_reproduce(req.parent_cell_id, protozoa_cell_ids_))
		return;

	protozoa_reproduce(protozoa_cell_ids_);
	all_cells_.at(req.parent_cell_id)->turn_off_reproduction();
}


void CellManager::normal_reproduce(const BirthRequest& req)
{
	CellBodyPair pair = create_cell();
	if (!pair.is_valid)
		return;
	// retrieve the parent cell and body
	Cell* parent_cell = all_cells_.at(req.parent_cell_id);
	Body* parent_body = bodies_->at(parent_cell->body_id_);
	parent_cell->turn_off_reproduction();
	// retrieve the offspring cell and body
	Body* offspring_body = bodies_->at(pair.body_id);
	Cell* offspring_cell = all_cells_.at(pair.cell_id);
	// create the offspring by filling in its genetics and other properties based on the parent cell
	create_offspring(*parent_cell, *parent_body, *offspring_cell, *offspring_body, true);
	// connecting the parent and childS
	create_temporary_tendon_connection(parent_cell->id_, offspring_cell->id_);
	// small random chance that this offspring has its own cell addition
	if (Random::rand01_float() < offspring_cell->get<CellGenome::AddCellChance>())
	{
		create_weak_offspring(offspring_cell->id_);
	}
}

void CellManager::create_temporary_tendon_connection(const cell_idx parent_id, const cell_idx offspring_id)
{
	// A weak breakable connection between the parent and child is made to keep the child around
	// for the full reproductive process
	int32_t new_tendon_id = create_tendon(parent_id, offspring_id);
	if (new_tendon_id == -1)
		return;
	Tendon* tendon = all_tendons_.at(new_tendon_id);

	// Setting the tendon attributes - it should keep a near constant length with no oscillation
	constexpr float tendon_death_chance = 1.f / 180.f; // 1 in 300 chance of breaking per frame
	constexpr float temporary_tendon_const = 0.1f;
	constexpr float  temporary_tendon_damping = 0.5f;
	constexpr float temporary_tendon_nutrient_rate = 0.f;

	tendon->death_chance_ = tendon_death_chance;

	using G = TendonGenome;
	tendon->genome.set_phenotypes({
		{ G::Frequency,            0.f },                              // no oscillation
		{ G::Amplitude,            0.f },                              // no oscillation -> vertical_shift alone sets rest_length
		{ G::VerticalShift,        0.2f },
		{ G::SpringConst,          temporary_tendon_const },
		{ G::Damping,              temporary_tendon_damping },
		{ G::NutrientTransferRate, temporary_tendon_nutrient_rate },
	});
}


void CellManager::apply_connection_requests()
{
	for (const ConnectionRequest& req : connection_requests)
	{
		// first we need to check that both cells are still alive
		Cell* cell = all_cells_.at(req.offspring_id);
		Cell* other_cell = all_cells_.at(req.connect_to_id);

		if (all_cells_.is_obj_active(cell->id_) == false || all_cells_.is_obj_active(other_cell->id_) == false)
			continue;

		// if the distance is suspiciously large, print

		int32_t new_tendon_id = create_tendon(static_cast<uint32_t>(req.offspring_id), static_cast<uint32_t>(req.connect_to_id));

		if (new_tendon_id == -1)
			continue;

		Tendon* new_tendon = all_tendons_.at(new_tendon_id);
		new_tendon->genome.sexually_reproduce(cell->tendon_genome, other_cell->tendon_genome);
	}

	connection_requests.clear();
}

void CellManager::create_weak_offspring(uint32_t parent_id)
{
	// This function creates a new offspring cell for the given parent cell, 
	// and connects them with a tendon that is weak and has low oscillation. 
	// The offspring is initialized with some random properties to ensure it doesn't cling too tightly to the parent.
	// This is so when this mutation occours it doesnt throw off the whole organism
	if (all_cells_.at(parent_id)->tendon_links_.is_full()) 
		return;


	CellBodyPair pair = create_cell();
	if (!pair.is_valid)
		return;

	Cell* parent_cell = all_cells_.at(parent_id);
	Body* parent_body = bodies_->at(parent_cell->body_id_);
	Cell* child_cell = all_cells_.at(pair.cell_id);
	Body* child_body = bodies_->at(pair.body_id);

	// creating a child which doesnt grab on too much
	child_cell->copy(*parent_cell);
	child_cell->tendon_genome.copy(parent_cell->tendon_genome);
	child_cell->mutate();
	child_cell->tendon_genome.mutate();

	child_cell->apply_initial_mass_to_body(child_body);
	child_cell->set_init_mass_curve_ceiling();
	child_cell->set_max_energy_nut_integrity(child_body->get_mass());

	const float half = parent_cell->get_energy() * 0.5f;
	parent_cell->set_energy(half);
	child_cell->set_energy(half);

	child_cell->set<CellGenome::Amplitude>(0.01f);
	child_cell->set<CellGenome::VerticalShift>(0.05f);

	int32_t tendon_id = create_tendon(parent_id, pair.cell_id);
	if (tendon_id < 0)
	{
		return;
	}
	Tendon* tendon = all_tendons_.at(tendon_id);

	// creating a tendon that is firm but doesnt oscilate mutch
	tendon->genome.sexually_reproduce(parent_cell->tendon_genome, child_cell->tendon_genome);

}

void CellManager::apply_matter_birth_requests()
{
	/* Creating new cell matter objects from the birth requests */
	for (const MatterBirthRequest& req : matter_birth_requests)
	{
		// creating the body for the cell matter
		Body* body = bodies_->emplace(true, true);
		if (body == nullptr)
			continue;

		// creating the cell matter object
		CellMatter* cell_matter = all_cell_matter_.emplace(true, true); // TODO create a creation Function;
		if (cell_matter == nullptr)
		{
			bodies_->remove(body); // if we couldnt create the cell matter, we need to remove the body we just created to avoid memory leaks
			std::cerr << "[ERROR]: Failed to create cell matter during initialization. Max cell matter reached.\n";
			continue;
		}

		// preparing the body and cell matter for use
		body->reset();
		cell_matter->reset_cell_matter();

		body->set_mass(req.mass);
		body->set_radius();
		body->set_pos(req.position);
		
		cell_matter->set_cell_matter_properties(req.inner_color, req.outer_color);
		cell_matter->body_id_ = body->id_;
		cell_matter->start_mass_ = req.mass;
	}

	matter_birth_requests.clear();
}


int32_t CellManager::create_tendon(const uint32_t cell_a_id, const uint32_t cell_b_id)
{
	if (are_connected(cell_a_id, cell_b_id)) return -1;

	// fetching the two cells
	Cell* cell_a = all_cells_.at(cell_a_id);
	Cell* cell_b = all_cells_.at(cell_b_id);

	// if either of the cells have reached their maximum number of connections, we cannot create a tendon between them
	if (cell_a->tendon_links_.is_full() || cell_b->tendon_links_.is_full())
		return -1;

	Tendon* tendon = all_tendons_.emplace(true, true);

	if (tendon == nullptr)
	{
		return -1;
	}
	tendon->reset();
	tendon->cell_A_id = cell_a_id;
	tendon->cell_B_id = cell_b_id;
	tendon->phase_ = cell_a->phase_; // a new tendon starts in step with its cells instead of fighting them

	cell_a->tendon_links_.add_connection(tendon->id_);
	cell_b->tendon_links_.add_connection(tendon->id_);

	return tendon->id_;
}


CellBodyPair CellManager::create_cell(sf::Vector2f position, bool random_genetics)
{
	// This is the safest way to create a cell with a body, all creation events Must go through this function to ensure that the cell and body are linked correctly.
	// if there are not any already avalable cells in the o_vector we create a new one

	// Finding a body
	Body* body = bodies_->emplace(true, true);
	if (body == nullptr)
		return { .is_valid = false };

	// Finding a cell
	Cell* cell = all_cells_.emplace(true, true);
	if (cell == nullptr)
	{
		// raise an error as there shouldnt be a situation where we have a body but no cell, this should never happen
		std::cerr << "[ERROR]: Failed to create cell during initialization. Max cells reached.\n";
		bodies_->remove(body);
		return { .is_valid = false };
	}

	// resetting the cell just incase it isnt brand new
	cell->recreate();

	// resetting the body just incase it isnt brand new
	body->reset();

	// connecting the two
	cell->body_id_ = body->id_;
	body->set_pos(position);

	if (random_genetics)
	{
		cell->randomize();
	}
	cell->apply_initial_mass_to_body(body);

	body->set_radius();

	register_birth_stat();

	return { cell->id_, body->id_, true };
}