#include "collision_resolver.h"
#include <algorithm>
#include <cmath>
#include <chrono>
#include <cstdint>



void CollisionResolver::add_particles_to_grid()
{
    const auto start = std::chrono::steady_clock::now();
    const int frame_parity = resolution_frame_ & 1;

    spatial_grid_.clear();
    const std::size_t body_slots = collision_bodies_->raw_object_store_.size();
    grid_build_positions_.resize(body_slots);
    grid_build_position_generations_.resize(body_slots, 0);

    std::uint32_t next_generation = grid_build_generation_ + 1;
    if (next_generation == 0)
    {
        std::fill(grid_build_position_generations_.begin(), grid_build_position_generations_.end(), 0);
        grid_build_generation_ = 0;
        next_generation = 1;
    }

    float interval_max_displacement_sq = 0.f;

    int i = 0;
    for (Body* entity : *collision_bodies_)
    {
        entity->nearby_ids_size_ = 0;
        const sf::Vector2f actual_pos = entity->get_pos();
        sf::Vector2f pos = actual_pos;
        const std::size_t id = entity->id_;

        if (grid_build_generation_ != 0 && grid_build_position_generations_[id] == grid_build_generation_)
        {
            const float dx = actual_pos.x - grid_build_positions_[id].x;
            const float dy = actual_pos.y - grid_build_positions_[id].y;
            interval_max_displacement_sq = std::max(interval_max_displacement_sq, dx * dx + dy * dy);
        }

        grid_build_positions_[id] = actual_pos;
        grid_build_position_generations_[id] = next_generation;

        // only add this particle to the grid if it matches this frame's parity
        //if ((i & 1) == frame_parity)

        if (pos.x < 0)
            pos.x = 0;

        if (pos.y < 0)
            pos.y = 0;

        if (pos.x > spatial_grid_.world_width)
            pos.x = spatial_grid_.world_width;

        if (pos.y > spatial_grid_.world_height)
            pos.y = spatial_grid_.world_height;
        
        spatial_grid_.add_object(pos.x, pos.y, entity->id_);

        ++i;
    }

    grid_build_generation_ = next_generation;
    for (WorkerTiming& timing : worker_timings_)
    {
        interval_max_displacement_sq = std::max(interval_max_displacement_sq, timing.max_quick_displacement_sq);
        timing.max_quick_displacement_sq = 0.f;
    }
    if (displacement_intervals_ > 0 || grid_builds_ > 0)
    {
        const float max_displacement = std::sqrt(interval_max_displacement_sq);
        max_displacement_sum_ += max_displacement;
        max_displacement_peak_ = std::max(max_displacement_peak_, max_displacement);
        ++displacement_intervals_;
    }

    grid_build_ns_ += static_cast<std::uint64_t>(
        std::chrono::duration_cast<std::chrono::nanoseconds>(
            std::chrono::steady_clock::now() - start).count());
    ++grid_builds_;
    const auto& stats = spatial_grid_.build_stats;
    grid_inserted_objects_ += stats.inserted_objects;
    grid_dropped_objects_ += stats.dropped_objects;
    grid_occupied_buckets_ += stats.occupied_buckets;
    grid_full_buckets_ += stats.full_buckets;
    grid_max_occupancy_ = std::max(grid_max_occupancy_, stats.max_occupancy);
}

void CollisionResolver::record_body_displacement(const Body* body, const unsigned worker_index)
{
    const std::size_t id = body->id_;
    if (grid_build_generation_ == 0)
        return;

    if (id >= grid_build_position_generations_.size() ||
        grid_build_position_generations_[id] != grid_build_generation_)
    {
        ++worker_timings_[worker_index].quick_bodies_without_baseline;
        return;
    }

    const sf::Vector2f pos = body->get_pos();
    const float dx = pos.x - grid_build_positions_[id].x;
    const float dy = pos.y - grid_build_positions_[id].y;
    const float displacement_sq = dx * dx + dy * dy;
    worker_timings_[worker_index].max_quick_displacement_sq =
        std::max(worker_timings_[worker_index].max_quick_displacement_sq, displacement_sq);
}
