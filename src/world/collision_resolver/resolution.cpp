#include "collision_resolver.h"
#include "collision_vector.h"
#include <algorithm>
#include <cmath>
#include <iostream>
#include <limits>
#include <cstdint>
#include <cstdlib>
#include <entities/body/body.h>
#include <SFML/Graphics/Rect.hpp>
#include <SFML/System/Vector2.hpp>
#include <Utils/o_vec/o_vector.hpp>
#include <Utils/spatial_grid/fixed_span.h>

thread_local FixedSpan<uint32_t> CollisionResolver::tl_nearby_ids_{ nearby_ids_max };

CollisionResolver::CollisionResolver(sf::Rect<float>* bounds, o_vector<Body>* entities,
	unsigned int init_thread_count, unsigned int max_collisions_per_thread, unsigned int max_particles)
	:
	thread_count_(init_thread_count), worker_timings_(init_thread_count), collision_bodies_(entities),
	spatial_grid_(2 << grid_power, 2 << grid_power, cell_max_capacity, bounds->size.x, bounds->size.y),
	collision_thread_pool_(static_cast<int>(thread_count_)),
	quick_collision_thread_pool_(static_cast<int>(thread_count_))
{
	collision_indexes_.resize(thread_count_, CollisionVector(max_collisions_per_thread));
	init_collision_jobs();
	collision_thread_pool_.set_jobs(collision_jobs_);
}

CollisionResolver::~CollisionResolver()
{
	std::uint64_t full_cells = 0;
	std::uint64_t full_worker_ns_min = std::numeric_limits<std::uint64_t>::max();
	std::uint64_t full_worker_ns_max = 0;
	std::uint64_t full_pair_checks = 0;
	std::uint64_t full_cache_truncations = 0;
	std::uint64_t full_cache_omitted = 0;
	std::uint64_t full_cache_ids = 0;
	std::uint64_t max_full_cache_ids = 0;
	std::uint64_t full_query_candidates = 0;
	std::uint64_t full_query_drops = 0;
	std::uint64_t quick_bodies = 0;
	std::uint64_t quick_worker_ns_min = std::numeric_limits<std::uint64_t>::max();
	std::uint64_t quick_worker_ns_max = 0;
	std::uint64_t quick_cached_ids = 0;
	std::uint64_t quick_pair_checks = 0;
	std::uint64_t quick_rejected_ids = 0;
	std::uint64_t quick_bodies_without_baseline = 0;
	float max_quick_displacement = 0.f;
	for (const WorkerTiming& timing : worker_timings_)
	{
		full_cells += timing.full_cells;
		full_worker_ns_min = std::min(full_worker_ns_min, timing.full_worker_ns);
		full_worker_ns_max = std::max(full_worker_ns_max, timing.full_worker_ns);
		full_pair_checks += timing.full_pair_checks;
		full_cache_truncations += timing.full_cache_truncations;
		full_cache_omitted += timing.full_cache_omitted;
		full_cache_ids += timing.full_cache_ids;
		max_full_cache_ids = std::max(max_full_cache_ids, timing.max_full_cache_ids);
		full_query_candidates += timing.full_query_candidates;
		full_query_drops += timing.full_query_drops;
		quick_bodies += timing.quick_bodies;
		quick_worker_ns_min = std::min(quick_worker_ns_min, timing.quick_worker_ns);
		quick_worker_ns_max = std::max(quick_worker_ns_max, timing.quick_worker_ns);
		quick_cached_ids += timing.quick_cached_ids;
		quick_pair_checks += timing.quick_pair_checks;
		quick_rejected_ids += timing.quick_rejected_ids;
		quick_bodies_without_baseline += timing.quick_bodies_without_baseline;
		max_quick_displacement = std::max(
			max_quick_displacement, std::sqrt(timing.max_quick_displacement_sq));
	}
	if (full_worker_ns_min == std::numeric_limits<std::uint64_t>::max())
		full_worker_ns_min = 0;
	if (quick_worker_ns_min == std::numeric_limits<std::uint64_t>::max())
		quick_worker_ns_min = 0;

	std::uint64_t collision_vector_grows = 0;
	for (const CollisionVector& collisions : collision_indexes_)
		collision_vector_grows += static_cast<std::uint64_t>(collisions.grow_count());

	const double avg_rebuild_interval = grid_builds_ > 1
		? static_cast<double>(rebuild_interval_sum_) / static_cast<double>(grid_builds_ - 1)
		: 0.0;
	const double avg_displacement = displacement_intervals_ > 0
		? static_cast<double>(max_displacement_sum_) / static_cast<double>(displacement_intervals_)
		: 0.0;
	const double avg_occupied_bucket_load = grid_occupied_buckets_ > 0
		? static_cast<double>(grid_inserted_objects_) / grid_occupied_buckets_
		: 0.0;

	std::cout << "[collision profiling] grid builds=" << grid_builds_
		<< ", total_ms=" << static_cast<double>(grid_build_ns_) / 1'000'000.0
		<< ", inserted=" << grid_inserted_objects_ << ", dropped=" << grid_dropped_objects_
		<< ", occupied_buckets=" << grid_occupied_buckets_
		<< ", avg_occupancy=" << avg_occupied_bucket_load << ", full_buckets=" << grid_full_buckets_
		<< ", max_occupancy=" << static_cast<unsigned>(grid_max_occupancy_) << '\n'
		<< "[collision profiling] rebuild interval ticks: avg=" << avg_rebuild_interval
		<< ", min=" << rebuild_interval_min_ << ", max=" << rebuild_interval_max_
		<< "; max body displacement: avg=" << avg_displacement
		<< ", peak=" << max_displacement_peak_ << '\n'
		<< "[collision profiling] prepare_ms=" << static_cast<double>(prepare_ns_) / 1'000'000.0
		<< " (" << prepare_calls_ << " calls), full_dispatch_ms="
		<< static_cast<double>(full_dispatch_ns_) / 1'000'000.0 << " (" << full_dispatches_
		<< " calls), quick_dispatch_ms=" << static_cast<double>(quick_dispatch_ns_) / 1'000'000.0
		<< " (" << quick_dispatches_ << " calls)\n"
		<< "[collision profiling] full: cells=" << full_cells
		<< ", worker_ms_min_max=" << static_cast<double>(full_worker_ns_min) / 1'000'000.0
		<< "/" << static_cast<double>(full_worker_ns_max) / 1'000'000.0
		<< ", pair_checks=" << full_pair_checks << ", collisions=" << full_collision_pairs_
		<< ", query_candidates=" << full_query_candidates << ", span_drops=" << full_query_drops
		<< ", cached_ids=" << full_cache_ids << ", max_neighbors_per_body=" << max_full_cache_ids
		<< ", cache_truncated_bodies=" << full_cache_truncations
		<< ", cache_omitted_ids=" << full_cache_omitted << '\n'
		<< "[collision profiling] cached: bodies=" << quick_bodies
		<< ", worker_ms_min_max=" << static_cast<double>(quick_worker_ns_min) / 1'000'000.0
		<< "/" << static_cast<double>(quick_worker_ns_max) / 1'000'000.0
		<< ", cached_ids=" << quick_cached_ids << ", pair_checks=" << quick_pair_checks
		<< ", rejected_cached_ids=" << quick_rejected_ids
		<< ", collisions=" << quick_collision_pairs_
		<< ", bodies_without_baseline=" << quick_bodies_without_baseline
		<< ", max_displacement_since_build=" << max_quick_displacement << '\n'
		<< "[collision profiling] resolution: calls=" << collision_resolution_calls_
		<< ", pairs=" << collision_pairs_resolved_
		<< ", total_ms=" << static_cast<double>(collision_resolution_ns_) / 1'000'000.0
		<< "; collision_vector_grows=" << collision_vector_grows << '\n';
}


void CollisionResolver::resolve_existing_detections()
{
	for (auto& collision_vector : collision_indexes_)
		collision_vector.clear();

	current_total_cells_ = collision_bodies_->occupied_count;
	if (current_total_cells_ == 0)
		return;

	next_work_.store(0, std::memory_order_relaxed);
	const auto start = std::chrono::steady_clock::now();
	quick_collision_thread_pool_.run_and_wait();
	quick_dispatch_ns_ += static_cast<std::uint64_t>(
		std::chrono::duration_cast<std::chrono::nanoseconds>(
			std::chrono::steady_clock::now() - start).count());
	++quick_dispatches_;
	for (const CollisionVector& collisions : collision_indexes_)
		quick_collision_pairs_ += static_cast<std::uint64_t>(collisions.size());
}


void CollisionResolver::handle_collision_resolutions()
{
	//debug_collision_duplicates(); // debugging

	const auto start = std::chrono::steady_clock::now();
	for (CollisionVector& collision_vector : collision_indexes_)
	{
		collision_pairs_resolved_ += static_cast<std::uint64_t>(collision_vector.size());
		resolve_collision_vector_collisions(collision_vector);
	}
	collision_resolution_ns_ += static_cast<std::uint64_t>(
		std::chrono::duration_cast<std::chrono::nanoseconds>(
			std::chrono::steady_clock::now() - start).count());
	++collision_resolution_calls_;
}

void CollisionResolver::resolve_collision_vector_collisions(CollisionVector& collision_vector)
{
	const int size = collision_vector.size();
	if (size == 0)
		return;

	Body* particle_a = nullptr;
	int cached_id = -1;

	for (CollisionPair pair : collision_vector)
	{
		if (pair.index_a != cached_id)
		{
			particle_a = collision_bodies_->at(pair.index_a);
			cached_id = pair.index_a;
		}

		resolve_pair_collision(particle_a, collision_bodies_->at(pair.index_b));
	}
}


void CollisionResolver::resolve_pair_collision(Body* a, Body* b)
{
	const float inv_mass_a = a->inv_mass();
	const float inv_mass_b = b->inv_mass();
	const float inv_mass_sum = inv_mass_a + inv_mass_b;
	assert(a->get_mass() > 0.f && b->get_mass() > 0.f);   // both massless/recycled: nothing to resolve

	const float contact_dist = a->get_radius() + b->get_radius();
	const sf::Vector2f offset = a->get_pos() - b->get_pos();   // points B -> A
	const float dist_sq = offset.lengthSquared();
	if (dist_sq >= contact_dist * contact_dist) return;

	// One sqrt. Exactly coincident bodies get an arbitrary normal instead of being skipped.
	float dist = std::sqrt(dist_sq);
	sf::Vector2f normal{ 1.f, 0.f };
	if (dist > 1e-6f) normal = offset / dist; else dist = 0.f;

	// Positional correction: the lighter body moves further
	const float penetration = contact_dist - dist;
	const sf::Vector2f correction = normal * (penetration * correction_factor / inv_mass_sum);
	a->translate(correction * inv_mass_a);
	b->translate(-correction * inv_mass_b);

	// Velocity resolution: skip if already separating
	const float closing_speed = (a->get_vel() - b->get_vel()).dot(normal);   // < 0 when approaching
	if (closing_speed >= 0.f) return;

	// J = (1 + e) * |v_n| / (1/m_a + 1/m_b): this is the reduced mass again
	const float j = -(1.f + restitution) * closing_speed / inv_mass_sum;
	const sf::Vector2f impulse = normal * j;

	a->apply_impulse(impulse);    // dv_a = J / m_a
	b->apply_impulse(-impulse);    // dv_b = J / m_b, opposite direction

	a->impulse_ += j;              // equal and opposite, so both bodies took the same magnitude
	b->impulse_ += j;
}


void CollisionResolver::close_program()
{

}