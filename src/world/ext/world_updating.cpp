#include "../world.h"
#include <algorithm>
#include <entities/body/body.h>
#include <entities/cell/cell.h>
#include <entities/genome/cell_genome.h>
#include <entities/food/food.h>
#include <iostream>
#include <ostream>
#include <SFML/Graphics/Rect.hpp>
#include <SFML/System/Vector2.hpp>
#include <SFML/Window/Mouse.hpp>
#include <simulation/context/sim_snapshot.h>
#include <utility>

// This function is called by the simulation thread to update the world state
// write_snapshot is written to so the renderer knows what to draw
void World::update(SimSnapshot& write_snapshot, const InputState& input)
{
	ARIA_ASSERT_ROLE(Sim);

	static bool warned = false;   // was printing every update
	if (!warned && get_entity_count() != static_cast<int>(bodies_.size()))
	{
		warned = true;
		std::cerr << "Warning: entity count mismatch! bodies_=" << bodies_.size()
			<< " entities=" << get_entity_count() << '\n';
	}

	world_circular_bounds_.bounds_radius = WorldSettings::bounds_radius;
	apply_input(input);

	if (should_tick_sim())
	{
		update_wall_params();
		const auto& dist = cell_manager_.get_generation_distribution();
		for (int i = 0; i < tick_sim_multiplier; ++i)
		{
			tick_sim();
			push_history(dist);
		}
		world_toggles.m_tick_frame_time = false;   // was a side effect inside should_tick_sim
	}

	drag_selected_cell_logic(input);
	cell_manager_.update_protozoa_tracker();
	fill_snapshot(write_snapshot, input);
}

void World::apply_input(const InputState& input)
{
	if (input.right_down)
	{
		WorldBorder area{ input.world_mouse, statistics_.mouse_radius };
		handle_right_click(area);          // sets dragging in drag mode
	}
	else if (dragging)
	{
		dragging = false;
		cell_manager_.deselect_cell();
	}
}

void World::push_history(const std::vector<float>& dist)
{
	const CellManagerStatistics& cm = cell_manager_.get_statistics();
	const FoodManagerStatistics& fm = food_manager_.get_statistics();
	m_history_.push(
		cell_manager_.get_cell_count(),      // live counts, not stats the snapshot patches later
		food_manager_.get_size(),
		dist,
		cm.average_mutation_strength,
		cm.average_offspring_count,
		cm.average_lifetime,
		cm.average_cells_per_protozoa,
		cm.average_tendon_count,
		cm.average_energy,
		cell_manager_.get_matter_count(),
		cell_manager_.get_all_tendons().size());
}

void World::update_wall_params()
{
	m_wall_params_.center = world_circular_bounds_.center_;
	m_wall_params_.world_radius = world_circular_bounds_.bounds_radius;
	m_wall_params_.repulsion_start = std::max(0.f, m_wall_params_.world_radius - kRepulsionZoneWidth);
	m_wall_params_.repulsion_start_sq = m_wall_params_.repulsion_start * m_wall_params_.repulsion_start;
	m_wall_params_.spring_k = kRepulsionCoeff / kRepulsionZoneWidth;
	m_wall_params_.gravity_k = world_toggles.central_gravity ? kCentralGravityCoeff : 0.f;
}

bool World::should_tick_sim() const
{
	return world_toggles.m_tick_frame_time || !world_toggles.paused;
}

void World::drag_selected_cell_logic(const InputState& input)
{
	if (dragging)
		cell_manager_.drag_selected_cell_to_point(input.world_mouse, cell_drag_strength);
}

void World::tick_sim()
{
	iteration_clock_.tick();
	statistics_.iteration_clock_dt = iteration_clock_.get_delta_time();
	statistics_.iterations_ = ++tick_count_;      // always advances, even with stats off

	food_manager_.update(tick_count_);
	cell_manager_.update(tick_count_);
	food_eat_resolver_.resolve(tick_count_);
	update_entities();

	if (!world_toggles.track_statistics)
		return;
	update_statistics();
	cell_manager_.update_100frame_stats(tick_count_);
}


// Splits `total` items evenly across `thread_count` threads and returns the
// [begin, end) range owned by `thread_index`. Returns {0, 0} if there's nothing to do.
static std::pair<int, int> compute_thread_range(int thread_index, int total, int thread_count)
{
	if (total == 0)
		return { 0, 0 };

	const int chunk_size = std::max(1, (total + thread_count - 1) / thread_count);
	const int begin = std::min(thread_index * chunk_size, total);
	const int end = std::min(begin + chunk_size, total);

	return { begin, end };
}

void World::bound_bodies_in_range(int begin, int end)
{
	for (int k = begin; k < end; ++k)
	{
		Body* body = bodies_.at(bodies_.occupied_list[k]);
		bound_body_to_world(body);
	}
}

void World::ensure_update_jobs_built()
{
	if (update_jobs_built_)
		return;

	updating_bodies_.clear();
	updating_bodies_.reserve(updating_threads);
	std::cout << "Building update jobs for " << updating_threads << " threads." << std::endl;

	for (int t = 0; t < (int)updating_threads; ++t)
	{
		updating_bodies_.emplace_back([this, t]
			{
				const auto [begin, end] = compute_thread_range(t, current_total_bodies_, (int)updating_threads);
				bound_bodies_in_range(begin, end);
			});
	}

	thread_pool_.set_jobs(updating_bodies_);   // only ever called once
	update_jobs_built_ = true;
}


void World::update_entities()
{
	bound_bodies();

	if (world_toggles.toggle_collisions)
		collision_resolver_.run(tick_count_);
}


void World::bound_bodies()
{
	current_total_bodies_ = bodies_.occupied_count;
	ensure_update_jobs_built();
	thread_pool_.run_and_wait();
}


void World::bound_body_to_world(Body* body)
{
	const WallParams& w = m_wall_params_;

	body->update_physics();

	const sf::Vector2f pos = body->get_pos();
	const float ox = pos.x - w.center.x;
	const float oy = pos.y - w.center.y;
	const float dist_sq = ox * ox + oy * oy;

	// Gravity + soft wall accumulated here, applied to the body once at the end.
	float fx = -ox * w.gravity_k;
	float fy = -oy * w.gravity_k;

	if (dist_sq > w.repulsion_start_sq)
	{
		const float dist = std::sqrt(dist_sq);   // > 0 here, since dist_sq > repulsion_start_sq >= 0
		const float inv_dist = 1.f / dist;
		const float nx = ox * inv_dist;               // outward unit normal
		const float ny = oy * inv_dist;
		const float limit = w.world_radius - body->get_radius() * 2.f;

		if (dist > limit)
		{
			// Hard wall: reflect velocity only if moving outward, then clamp onto the limit.
			const sf::Vector2f vel = body->get_vel();
			const float outward = vel.x * nx + vel.y * ny;
			if (outward > 0.f)
			{
				const float j = (1.f + kBounceCoeff) * outward;
				body->set_vel({ vel.x - nx * j, vel.y - ny * j });
			}
			body->set_pos({ w.center.x + nx * limit, w.center.y + ny * limit });
		}
		else
		{
			// Soft wall: force = kRepulsionCoeff * depth^2 * width, which simplifies to spring_k * penetration^2.
			const float pen = dist - w.repulsion_start;
			const float mag = w.spring_k * pen * pen;
			fx -= nx * mag;
			fy -= ny * mag;
		}
	}

	body->apply_force({ fx, fy });
	body->impulse_ = 0.f;
}

void World::debug_sanity_checks()
{
	for (const Cell* cell : cell_manager_.get_all_cells())
	{
		const Body* body = bodies_.at(cell->body_id_);

		if (!bodies_.is_obj_active(cell->body_id_))
		{
			std::cout << "Removing MissMatched cell with body_id: " << cell->body_id_ << std::endl;
			bodies_.remove(cell->body_id_);
		}
	}

	for (const Food* cell : food_manager_.get_food_vector())
	{
		const Body* body = bodies_.at(cell->body_id_);

		if (!bodies_.is_obj_active(cell->body_id_))
		{
			std::cout << "Removing MissMatched food with body_id: " << cell->body_id_ << std::endl;
			bodies_.remove(cell->body_id_);
		}
	}

	for (Body* body : bodies_)
	{
		// Finding out if the body is missing a cell or food
		if (!cell_manager_.has_cell_with_body_id(body->id_) && !food_manager_.has_food_with_body_id(body->id_))
		{
			std::cout << "MissMatched body with id: " << body->id_ << std::endl;
			//bodies_.remove(body->id_);
		}
	}
}