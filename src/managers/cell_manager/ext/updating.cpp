#include "../cell_manager.h"
#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <entities/body/body.h>
#include <entities/cell/cell.h>
#include <entities/matter/CellMatter.h>
#include <entities/spring/tendon.h>
#include <iostream>
#include <SFML/Graphics/Rect.hpp>
#include <SFML/System/Vector2.hpp>
#include <SFML/Window/Mouse.hpp>
#include <simulation/context/sim_snapshot.h>
#include <Utils/spatial_grid/simple_spatial_grid.h>

bool CellManager::deselect_cell()
{
	if (protozoa_tracker_.selected_id == -1)
		return false;
	protozoa_tracker_.selected_id = -1;
	protozoa_tracker_.is_active = false;

	return true;
}

void CellManager::clear_cell_matter()
{
	for (CellMatter* matter : all_cell_matter_)
	{
		remove_cell_matter(matter->id_);
	}
}


void CellManager::add_new_cells_to_grid()
{
	new_born_cell_grid_.clear();

	for (Cell* cell : all_cells_)
	{
		bool is_newborn = cell->internal_clock_ < CellSettings::infant_time;
		bool is_first_gen = cell->generation() == 0; // we dont want the initial cells during the sim start to all tangle
		if (!is_newborn || is_first_gen)
			continue;

		Body* body = bodies_->at(cell->body_id_);
		const sf::Vector2f pos = body->get_pos();
		new_born_cell_grid_.add_object(pos.x, pos.y, cell->id_);
	}
}


void CellManager::update(int iterations)
{
	if (extinction_event)
		return;

	// this has to happen before we move about the cells
	add_new_cells_to_grid();

	// if we have a selected cell and it has died, we need to deselect it to avoid null errors
	if (protozoa_tracker_.selected_id == -1 || !all_cells_.at(protozoa_tracker_.selected_id)->is_alive())
	{
		protozoa_tracker_.deactivate();
	}
	// NOTE:
	// the order MUST be reproduction -> death -> updating
	// if any bugs involving stray connections arise in the future, it is likely due to this order being changed

	// --------------- reproductive system ---------------
	collect_connection_requests(); // Connection Requests are collected here, but not applied yet
	apply_connection_requests();

	collect_reproduction_requests();
	apply_reproduction_requests();

	apply_matter_birth_requests();

	// --------------- death management ---------------
	collect_cell_death_requests();
	collect_matter_death_requests();
	collect_tendon_death_requests();

	apply_cell_death_requests();
	apply_matter_death_requests();
	apply_tendon_death_requests();

	// --------------- updating cells and matter ---------------
	spawn_immune = iterations < init_spring_immunity_time;

	update_tendons(spawn_immune);
	update_cells();
	update_cell_matter();

	check_for_extinction_event();

	// --------------- statistics ---------------
	// This threshold affects cell-death behavior, so advance it every tick.
	statistics_.min_speed += delta_min_speed;
	constexpr int aggregate_statistics_interval = 30;
	if (iterations == 1 || iterations % aggregate_statistics_interval == 0)
		update_statistics();
}

void CellManager::update_cells()
{
	current_total_cells_ = all_cells_.occupied_count;
	ensure_update_jobs_built();
	thread_pool_.run_and_wait();
}

void CellManager::update_cell_matter()
{
	for (CellMatter* matter : all_cell_matter_)
	{
		Body* body = bodies_->at(matter->body_id_);
		matter->update(body);
	}
}

void CellManager::update_cell(Cell* cell)
{
	Body* body = bodies_->at(cell->body_id_);
	cell->update_statistics();

	cell->update_organics(body->get_mass(), {
	.immune = spawn_immune,
	.friction_energy_loss = toggles_.friction_energy_loss,
	.old_age_decay = toggles_.old_age_death,
	.maintenance_cost = toggles_.maintenance_cost
		});
	
	const float delta_mass = cell->grow(body->get_mass());
	body->add_mass(delta_mass);
	body->set_radius();
	
	body->apply_drag(cell->cell_calculated_drag_ * cell->env_drag_scale_);
	cell->env_drag_scale_ = 1.f;

	speed_tax_cell(cell);
	impulse_tax_cell(cell, body->impulse_);
}

void CellManager::impulse_tax_cell(Cell* cell, const float impulse) const
{
	/* Apply a tax to the cell based on the impulse it has received, sort of like a collision injury */
	if (impulse < impulse_damage_thresh || spawn_immune || !toggles_.collision_integrity_damage_)
		return;

	float damage = -(impulse - impulse_damage_thresh) * impulse_damage_multiplier;
	damage = std::max(damage, -cell->max_integrity * max_single_hit_integrity_fraction);

	cell->change_integrity(damage);
	cell->cumulative_collision_damage_ += std::abs(damage);
}

void CellManager::collect_connection_requests()
{
	for (Cell* cell : all_cells_)
		if (cell->should_try_connect_to_others())
			try_connect_newborn_cell(cell);
}


void CellManager::update_position_container(RenderData& rend_data, const sf::FloatRect& visible_bounds, const bool show_only_newborns, const bool show_cells, const bool show_matter)
{
	rend_data.tendon_connections.clear();
	if (show_cells)
	{
		add_cells_to_render_data(rend_data, visible_bounds, show_only_newborns);
		add_tendons_to_render_data(rend_data, visible_bounds, show_only_newborns);
	}

	if (!show_only_newborns && show_matter)
		add_matter_to_render_data(rend_data, visible_bounds);
}


// updating.cpp
void CellManager::try_connect_newborn_cell(Cell* cell)
{
	Body* body = bodies_->at(cell->body_id_);
	const sf::Vector2f pos = body->get_pos();

	nearby_cell_ids.clear();
	new_born_cell_grid_.find(pos.x, pos.y, &nearby_cell_ids);

	for (int i = 0; i < nearby_cell_ids.count; ++i)
	{
		cell_idx other_cell_id = nearby_cell_ids[i];
		if (other_cell_id == cell->id_)
			continue;

		// Canonical ordering: only the lower-id cell in a pair ever issues
		// the request. Both cells sit in the same grid and would otherwise
		// discover each other independently -> two requests, two tendons.
		if (cell->id_ > other_cell_id)
			continue;

		Cell* other_cell = all_cells_.at(other_cell_id);

		if (cell->already_connected_to(other_cell_id))
			continue;

		sf::Vector2f dir = pos - bodies_->at(other_cell->body_id_)->get_pos();
		float dist_sq = dir.lengthSquared();
		float search_rad = cell->get <CellGenome::NewbornSearchRadius>();

		if (dist_sq < search_rad * search_rad)
		{
			connection_requests.push_back(ConnectionRequest{ (int32_t)cell->id_, (int32_t)other_cell->id_ });
			cell->register_connection(other_cell_id);
			other_cell->register_connection(cell->id_);
		}
	}
}


void CellManager::update_tendons(bool immune)
{
	tendons_for_physics_.clear();
	tendon_update_immune_ = immune;

	// Organic updates mutate shared endpoint cells, so preserve tendon order.
	for (Tendon* tendon : all_tendons_)
	{
		if (tendon->is_tendon_broken()) continue;

		Cell* cell_a = all_cells_.at(tendon->cell_A_id);
		Cell* cell_b = all_cells_.at(tendon->cell_B_id);

		bool true_immune = immune || !toggles_.tendon_stress_integrity_damage;
		tendon->update_organics(*cell_a, *cell_b, !true_immune, toggles_.work_done_energy);

		// Newly broken tendons still receive physics this tick, as before.
		tendons_for_physics_.push_back({
			tendon,
			bodies_->at(cell_a->body_id_),
			bodies_->at(cell_b->body_id_)
		});
	}

	if (tendons_for_physics_.empty())
		return;

	current_total_tendons_ = static_cast<int>(tendons_for_physics_.size());
	if (WorldSettings::updating_threads > 1)
	{
		ensure_update_jobs_built();
		ensure_tendon_physics_jobs_built();
		thread_pool_.set_jobs(tendon_physics_jobs_);
		thread_pool_.run_and_wait();
		thread_pool_.set_jobs(updating_bodies_);
	}
	else
	{
		for (const TendonUpdateWork& work : tendons_for_physics_)
			update_tendon_physics(work);
	}

	for (const TendonUpdateWork& work : tendons_for_physics_)
	{
		// Endpoint bodies may be shared, so accumulate forces in tendon order.
		work.body_a->apply_force(work.tendon->movement_vector);
		work.body_b->apply_force(-work.tendon->movement_vector);
	}
}

void CellManager::update_tendon_physics(const TendonUpdateWork& work)
{
	Tendon* tendon = work.tendon;
	Body* body_a = work.body_a;
	Body* body_b = work.body_b;

	const float ma = body_a->get_mass(), mb = body_b->get_mass();
	const float reduced_mass = (ma * mb) / (ma + mb);

	const physics_stats stats{
		.extension_fraction = tendon->extension_ratio,
		.spring_constant = tendon->get_spring_constant(),
		.damping = tendon->genome.get<TendonGenome::Damping>(),
		.min_rest_length = (body_a->get_radius() + body_b->get_radius()) * 1.02f,
		.reduced_mass = reduced_mass };
	const physics_toggles physics_options{
		.disable_length_breakage = tendon_update_immune_ || !toggles_.tendon_too_long_breakage,
		.disable_force_breakage = tendon_update_immune_ || !toggles_.tendon_too_much_force_breakage
	};

	tendon->update_physics(
		{ body_a->get_pos(), body_a->get_vel(), body_b->get_pos(), body_b->get_vel() },
		physics_options, stats);
}


void CellManager::check_for_extinction_event()
{
	// if protozoas are still alivee or if auto reset on extinction is disabled, we dont need to do anything
	if (all_cells_.size() >= extincion_threshold)
		return;

	// printing statistics about the simulation
	std::cout << "Extinction event occurred\n";

	extinction_event = true;
}