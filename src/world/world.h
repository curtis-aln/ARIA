#pragma once

#include "../managers/cell_manager/cell_manager.h"
#include "../managers/food_manager/food_manager.h"

#include <SFML/Graphics/RenderWindow.hpp>
#include "../simulation/context/latest_value.h"
#include "../simulation/context/thread_role.h"

#include "../managers/cell_manager/cell_manager_settings.h"
#include "../managers/cell_manager/organism_tracker/organism_tracker.h"
#include "world_settings.h"

#include "collision_resolver/collision_resolver.h"

#include "../simulation/context/sim_snapshot.h"
#include "../Utils/o_vec/o_vec_debug.h"
#include "../Utils/spatial_grid/simple_spatial_grid.h"
#include "../Utils/thread_pool.h"

#include "food_eat_resolver/food_eat_resolver.h"
#include "world_border.h"
#include "world_renderer/world_renderer.h"
#include <entities/body/body.h>
#include <entities/cell/cell.h>
#include <entities/food/food.h>
#include <entities/spring/spring.h>
#include <functional>
#include <managers/food_manager/food_manager_settings.h>
#include <SFML/Graphics/Rect.hpp>
#include <SFML/System/Vector2.hpp>
#include <SFML/Window/Keyboard.hpp>
#include <simulation/context/sim_command.h>
#include <simulation/settings/settings.h>
#include <Utils/custom_clock.h>
#include <Utils/o_vec/o_vector.hpp>
#include <vector>

#include <environment/env_forces.h> 


// instead of recalculating the wall parameters for each body, we can calculate them once per frame and store them in this struct
struct WallParams
{
	sf::Vector2f center;
	float world_radius;
	float repulsion_start;
	float repulsion_start_sq;
	float spring_k;   // kRepulsionCoeff / kRepulsionZoneWidth
	float gravity_k;  // kCentralGravityCoeff, or 0 when the toggle is off
};


class World : public WorldSettings
{
	friend struct WorldSerializer;

	unsigned max_entities = CellManagerSettings::max_cells + FoodManagerSettings::max_food;

	sf::RenderWindow* m_window_ = nullptr;

	PopulationHistory m_history_;

	// For calculating iterations per second
	CustomClock<SimulationSettings::frame_smoothing> iteration_clock_{};

	WorldBorder        world_circular_bounds_{ { bounds_radius, bounds_radius }, bounds_radius };
	sf::FloatRect world_rect_bounds_{ { 0.f, 0.f },{ bounds_radius * 2.f, bounds_radius * 2.f } };

	WorldStatistics statistics_{}; // Statistics accumulated each tick by the update thread.

	WallParams m_wall_params_{};

	// for the physics updating 
	// both food and cells query id's from this vector
	o_vector<Body> bodies_{ max_entities };

	float tex_rad = 120;

	EnvState env_{}; 


	FoodManager        food_manager_{ m_window_, &world_circular_bounds_, &bodies_ };
	CellManager 	  cell_manager_{ m_window_ , &world_circular_bounds_, &bodies_ };

	sf::FloatRect bounds = { { 0, 0 },{ bounds_radius * 2, bounds_radius * 2 } };

	CollisionResolver collision_resolver_{ &bounds, &bodies_, updating_threads, max_entities, max_entities };
	FoodEatResolver food_eat_resolver_{
		&food_manager_.get_food_vector(), &bodies_, &cell_manager_.get_all_cells(),
		updating_threads, max_entities / updating_threads, bounds };

	WorldRenderer world_renderer_{
		m_window_,
		collision_resolver_.get_grid(),
		&food_eat_resolver_.get_spatial_grid(),
		cell_manager_.get_new_born_cell_grid(),
		world_rect_bounds_,
		world_circular_bounds_ };


	std::vector<std::function<void()>> updating_bodies_;
	BarrierThreadPool thread_pool_{ (int)updating_threads };
	PoolDispatchProbe update_pool_probe_{ "World::bound_bodies" };

	int  current_total_bodies_ = 0;
	bool update_jobs_built_ = false;

	// debugging o_vectors
	OVecDebug<Cell> dbg_cells_{ cell_manager_.get_all_cells() };
	OVecDebug<Food> dbg_food_{ food_manager_.get_food_vector() };
	OVecDebug<Body> dbg_bodies_{ bodies_ };
	OVecDebug<Tendon> dbg_tendons_{ cell_manager_.get_all_tendons() };

public:
	// ── Toggles — written by ImGui (main thread), read by update thread ──────
	// Safe to read/write without locking while the threads are not simultaneously
	// accessing them; copy into SharedState before handing to the update thread.
	WorldToggles world_toggles;

	bool dragging = false;

	int tick_count_ = 0;


public:
	explicit World(sf::RenderWindow* window = nullptr);

	// ── Update ───────────────────────────────────────────────────────────────
	// A null snapshot skips render-data export while world updates still run.
	void update(SimSnapshot* write_snapshot, const InputState& input);     // public

	void ensure_update_jobs_built();

	// ── Render ───────────────────────────────────────────────────────────────
	void render(sf::RenderTarget& target, const SimSnapshot& snapshot, sf::Vector2f mouse_pos);

	void handle_world_event(SimCommand& cmd);
	void reset_world();

	const WorldBorder& get_world_border() const { return world_circular_bounds_; }
	void set_border_alpha(const float a) { world_renderer_.border_alpha_ = a; }


	// ── Accessors — spatial grids / food ─────────────────────────────────────
	SimpleSpatialGrid* get_spatial_grid() { return collision_resolver_.get_grid(); }

	FoodManager* get_food_manager() { return &food_manager_; }
	const FoodManager* get_food_manager() const { return &food_manager_; }
	const CellManager* get_cell_manager() const { return &cell_manager_; }
	CellManager* get_cell_manager() { return &cell_manager_; }

	PopulationHistory& get_population_history() { return m_history_; }

	int get_entity_count() const { return cell_manager_.get_cell_count() + food_manager_.get_size() + cell_manager_.get_matter_count(); }
	int get_cell_count() const { return cell_manager_.get_cell_count(); }
	int get_food_count() const { return food_manager_.get_size(); }

	// world.h
	static SpatialGridData get_grid_data(SimpleSpatialGrid* grid);
	void calculate_spatial_grid_statistics(SimpleSpatialGrid* grid, SpatialGridData& data);

	// ── Statistics getters — read by ImGui from snapshot ─────────────────────
	WorldStatistics& get_statistics() { return statistics_; }

	void render_springs(const SimSnapshot& snapshot);

	// ── Selection ─────────────────────────────────────────────────────────────
	bool handle_mouse_click(sf::Vector2f mouse_position);
	void keyboardEvents(const sf::Keyboard::Key& event_key_code);

	void handle_right_click(WorldBorder& spawn_area);

private:
	struct PrimitiveSelection   // selected food or matter; cells are tracked by CellManager
	{
		SelectionKind kind = SelectionKind::None;
		int      id = -1;
		uint32_t body_id = 0;
		uint32_t age = 0;       // goes backwards if the slot was reused
	} selection_{};


	void update_environment();
	void handle_env_command(const SimCommand& cmd);

	void select_at_point(sf::Vector2f pos);
	void clear_selection();
	void fill_selection_snapshot(SimSnapshot* snapshot);

	void fill_snapshot(SimSnapshot& snapshot, const InputState& input);
	void apply_input(const InputState& input);

	void update_entities();
	void bound_bodies();
	void bound_body_to_world(Body* body);

	void copy_render_data_to_snapshot(SimSnapshot& snapshot);
	void copy_spatial_grids_to_snapshot(SimSnapshot& snapshot);

	void nearby_food_information(const ProtozoaTracker& protozoa) const;

	int check_mouse_press(const ProtozoaTracker& protozoa, sf::Vector2f mousePosition, bool tolerance_check) const;



	void debug_sanity_checks();

	void update_statistics();

	void resolve_food_interactions();

	void drag_selected_cell_logic(const InputState& input);
	void tick_sim();

	bool should_tick_sim() const;

	void bound_bodies_in_range(int begin, int end);

	void push_history(const std::vector<float>& dist);

	void update_wall_params();
};
