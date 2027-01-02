#pragma once

#include "../../Utils/o_vec/o_vector.hpp"

#include "cell_manager_settings.h"

#include "../../entities/cell/cell.h"
#include "../../entities/spring/tendon.h"
#include "world/world_border.h"

#include "../../simulation/context/sim_snapshot.h"
#include "../../simulation/context/render_data.h"

#include "organism_tracker/organism_tracker.h"

#include <array>
#include <cstdint>
#include <deque>
#include <entities/body/body.h>
#include <entities/matter/CellMatter.h>
#include <functional>
#include <SFML/Graphics/Color.hpp>
#include <SFML/Graphics/Rect.hpp>
#include <SFML/Graphics/RenderWindow.hpp>
#include <SFML/System/Vector2.hpp>
#include <simulation/context/sim_command.h>
#include <Utils/spatial_grid/fixed_span.h>
#include <Utils/spatial_grid/simple_spatial_grid.h>
#include <Utils/thread_pool.h>
#include <vector>
#include <world/world_settings.h>

struct OrganismBlueprint;

struct CellBodyPair
{
	uint32_t cell_id{};
	uint32_t body_id{};

	bool is_valid{};
};


/* How reproduction works, in detail
when a cell has enough energy its sets reproduce = true
the protozoa manager detects this and
- cell.reproduce = false;
- makes a create cell request

The birth manager then processes this request by
- creating a new cell
- cell.offspring_index = the index of the new cell
- a temporary tendon is made between the parent cell and the new cell

This keeps happening until a tendon detects that both its cell's have a valid offspring index
The tendon then
- sets cell_a.connection_index = cell_b.offspring_index;
- cell_a.tendon_to_copy_index = id; this is the tendon data that will be used
This tells the protozoa manager what to connect (cell_a.connection_index, cell_b.offspring_index)

The connection request is detected
 */


struct BirthRequest
{
	uint32_t parent_cell_id;
};

struct MatterBirthRequest
{
	sf::Vector2f position;
	float mass;
	sf::Color inner_color;
	sf::Color  outer_color;
};

struct ConnectionRequest
{
	int32_t offspring_id;
	int32_t connect_to_id;
};

inline static constexpr uint16_t max_mouse_selection_count = static_cast<uint16_t>(10000);

// A Class which handles all protozoa related stuff in the world. updating, collisions, reproduction, etc.
class CellManager : protected CellManagerSettings
{
	friend struct WorldSerializer;

	struct TendonUpdateWork
	{
		Tendon* tendon;
		Body* body_a;
		Body* body_b;
	};

	sf::RenderWindow* m_window_ = nullptr;
	WorldBorder* world_bounds_ = nullptr;

	uint8_t total_max_capacity = WorldSettings::collision_max_capacity * static_cast<uint8_t>(9);
	FixedSpan<obj_idx> nearby_food_ids{ total_max_capacity };
	FixedSpan<obj_idx> nearby_cell_ids{ total_max_capacity };

	// header
	std::deque<float> recent_lifetimes_;
	float recent_lifetimes_sum_ = 0.f; // a vector storing the lifetimes of the 500 most recent protozoa deaths, used to calculate average_lifetime_

	std::vector<float> distribution_{}; // a vector storing the generation of all protozoa in the world, used to calculate average generation

	// used to store requests for new protozoa to be created, and for new connections to be made between cells
	std::vector<BirthRequest> cell_birth_requests;
	std::vector<MatterBirthRequest> matter_birth_requests;
	std::vector<ConnectionRequest> connection_requests;
	std::vector<uint32_t> tendon_death_requests;
	CellManagerStatistics statistics_{};

	// death requests stop us from removing cells while we are iterating over them, we store the ids of the cells to be removed here and remove them after the iteration is done
	std::vector<cell_idx> cell_death_requests_;
	std::vector<cell_idx> matter_death_requests_;

	// main body class is kept in the world class, we keep a pointer to it here so we can access it
	o_vector<Body>* bodies_;

	// the main data structure for storing all protozoa in the world, this is a custom vector class that allows for fast iteration over active objects
	o_vector<Cell> all_cells_;
	o_vector<Tendon> all_tendons_;
	o_vector<CellMatter> all_cell_matter_;

	// This builds a model around a protozoa that doesnt globally exist, so it can be monitored and learned about
	ProtozoaTracker protozoa_tracker_{};

	std::vector<std::function<void()>> updating_bodies_;
	std::vector<TendonUpdateWork> tendons_for_physics_;
	std::vector<std::function<void()>> tendon_physics_jobs_;
	BarrierThreadPool thread_pool_{ (int)WorldSettings::updating_threads };
	bool update_jobs_built_ = false;
	bool tendon_physics_jobs_built_ = false;
	int  current_total_cells_ = 0;
	int current_total_tendons_ = 0;
	bool tendon_update_immune_ = false;

	// this spatial grid holds new born cells so that the they can form connections between other newly born cells
	uint32_t cells_x = 2 << WorldSettings::birth_cell_power;
	SimpleSpatialGrid new_born_cell_grid_{ cells_x, cells_x, WorldSettings::birth_max_capacity, WorldSettings::bounds_radius * 2.0f, WorldSettings::bounds_radius * 2.0f };

	bool spawn_immune = false;

	// easy reproduction
	static constexpr int max_protozoa_cells = 10;
	FixedSpan<cell_idx> protozoa_cell_ids_{ max_protozoa_cells };

public:
	CellManagerToggles toggles_{};

	// These two are used for when the mouse wants to manipulate cells and matter inside of a certain radius
	FixedSpan<cell_idx, uint16_t> selected_cells_indexes_{ max_mouse_selection_count };
	FixedSpan<cell_idx, uint16_t> selected_matter_indexes_{ max_mouse_selection_count };

	bool extinction_event = false;

public:
	// Constructor
	CellManager(sf::RenderWindow* window, WorldBorder* world_bounds, o_vector<Body>* bodies);
	void reset_cell_manager();

	// entries
	void handle_cell_manager_event(SimCommand& cmd);
	void mutate_selected_protozoa();
	void update(int iterations);
	void update_position_container(RenderData& rend_data, const sf::FloatRect& visible_bounds, const bool show_only_newborns, const bool show_cells, const bool show_matter);
	
	void update_protozoa_tracker();
	bool has_selected_protozoa() const { return protozoa_tracker_.selected_id != -1; }
	void fill_snapshot(SimSnapshot& snapshot, sf::FloatRect& visible_bounds) const;

	// user input & mouse handling
	void create_new_protozoa(int count, WorldBorder* spawn_area);
	void drag_selected_cell_to_point(const sf::Vector2f& target_position, const float move_fraction);
	void remove_cells_in_radius(const sf::Vector2f& position, const float radius);
	void influence_cell_velocities_in_radii(const sf::Vector2f& position, const float radius, const float intensity);
	void kill_selected_protozoa();
	void force_reproduce_selected_protozoa();

	void consume_matter(const uint32_t id) { remove_cell_matter(id); }

	// data fetching
	unsigned get_cell_count() const { return all_cells_.size(); }
	unsigned get_matter_count() const { return all_cell_matter_.size(); }

	bool spawn_organism(const OrganismBlueprint& blueprint, sf::Vector2f position);

	bool has_cell_with_body_id(int body_id);

	Cell* find_cell_by_id(const int id) { return all_cells_.at(id); }
	Cell* find_cell_at_point(const sf::Vector2f mouse_position, bool make_selected_cell);
	
	const sf::Vector2f get_cell_pos(int cell_id);
	const void set_cell_pos(int cell_id, const sf::Vector2f& position);
	
	Body* get_cell_body(int cell_id);

	const sf::Vector2f get_selected_protozoa_pos() const;

	const o_vector<Cell>& get_all_cells() const { return all_cells_; }
	const o_vector<Tendon>& get_all_tendons() const { return all_tendons_; }
	const o_vector<CellMatter>& get_all_cell_matter() const { return all_cell_matter_; }

	o_vector<Cell>& get_all_cells() { return all_cells_; }
	o_vector<Tendon>& get_all_tendons() { return all_tendons_; }

	SimpleSpatialGrid* get_new_born_cell_grid() { return &new_born_cell_grid_; }


	// selected cell management
	bool deselect_cell();

	const Cell* get_selected_cell() const
	{ 
		cell_idx id = protozoa_tracker_.selected_id;
		return all_cells_.at(id); 
	}

	// public statistics
	CellManagerStatistics& get_statistics() { return statistics_; }
	const std::vector<float>& get_generation_distribution();
	void update_100frame_stats(int iterations);
	void update_statistics();


private: // only functions this class can access
	// Utility

	void create_offspring(Cell& parent, Body& parent_body, Cell& child, Body& child_body, const bool mutate);

	bool is_protozoa_selected();


	template<typename T>
	void gather_objects_in_radius(FixedSpan<cell_idx, uint16_t>& indexes, const o_vector<T>& objects, const sf::Vector2f& position, const float radius);

	void check_for_extinction_event();
	void inject_selected_protozoa(bool is_energy, float amount);

	// statistics 
	void register_death_stat(const float lifetime, const bool had_offspring);
	void register_birth_stat();

	// updating
	void update_tendons(bool immune);
	void update_tendon_physics(const TendonUpdateWork& work);
	void update_cells();
	void update_cell_matter();
	void update_cell(Cell* cell);
	void impulse_tax_cell(Cell* cell, const float impulse) const;
	void collect_connection_requests();

	void add_cells_to_render_data(RenderData& rend_data, const sf::FloatRect& visible_bounds, const bool show_only_newborns);
	void add_tendons_to_render_data(RenderData& rend_data, const sf::FloatRect& visible_bounds, const bool show_only_newborns);
	void add_matter_to_render_data(RenderData& rend_data, const sf::FloatRect& visible_bounds);

	void ensure_update_jobs_built();
	void ensure_tendon_physics_jobs_built();

	// newly born cells
	void add_new_cells_to_grid();
	void try_connect_newborn_cell(Cell* cell);


	void clear_cell_matter();



	// birth - tendons
	int32_t create_tendon(const uint32_t cell_a_id, const uint32_t cell_b_id);
	void create_weak_offspring(uint32_t parent_id);
	void create_temporary_tendon_connection(const cell_idx parent_id, const cell_idx offspring_id);
	void apply_matter_birth_requests();
	void apply_connection_requests();

	// birth - cells
	CellBodyPair create_cell(sf::Vector2f position = { 0, 0 }, bool random_genetics = false);
	bool are_connected(cell_idx a, cell_idx b);
	void collect_reproduction_requests();
	void apply_reproduction_requests();

	void check_prune_cells();

	void easy_reproduce(const BirthRequest& req);

	void normal_reproduce(const BirthRequest& req);

	// birth - whole protozoa
	void clone_selected_protozoa();
	bool can_protozoa_reproduce(const cell_idx start_id, FixedSpan<cell_idx>& out_cell_ids);
	void create_protozoa_from_pool(const sf::Vector2f position, const unsigned max_cells, const unsigned max_springs);
	void protozoa_reproduce(FixedSpan<cell_idx>& old_ids);

	void apply_structural_mutations(std::array<cell_idx, max_protozoa_cells>& cell_ids, int cell_count);

	void add_tendon_mutation(std::array<cell_idx, max_protozoa_cells>& cell_ids, int cell_count, const Cell* cell);

	sf::Vector2f calculate_organism_centre(FixedSpan<cell_idx>& cell_ids);
	float        calculate_organism_radius(FixedSpan<cell_idx>& cell_ids, const sf::Vector2f& centre);
	sf::Vector2f calculate_clone_offset(FixedSpan<cell_idx>& parent_ids);

	int32_t clone_cell(cell_idx parent_cell_id, const sf::Vector2f& offset);
	bool    clone_tendon(uint32_t parent_tendon_id, cell_idx offspring_cell_a, cell_idx offspring_cell_b);

	// death - cell matter
	void collect_matter_death_requests();
	void apply_matter_death_requests();
	void remove_cell_matter(cell_idx matter_id);


	// death - cell
	void collect_cell_death_requests();
	void apply_cell_death_requests();
	void remove_cell(cell_idx cell_id);
	void speed_tax_cell(Cell* cell);


	// death - tendons
	void collect_tendon_death_requests();
	void apply_tendon_death_requests();

	void debug_check_tendon_death_request_duplicates();

	void check_for_dangling_tendons();
	void remove_tendon(uint32_t tendon_id);
};