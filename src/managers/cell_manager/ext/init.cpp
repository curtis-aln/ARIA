#include "../cell_manager.h"

CellManager::CellManager(sf::RenderWindow* window, WorldBorder* world_bounds, o_vector<Body>* bodies) 
	: m_window_(window), world_bounds_(world_bounds), bodies_(bodies), 
	all_cells_(max_cells), all_tendons_(max_cells), all_cell_matter_(max_cells)
{
	tendons_for_physics_.reserve(max_cells);

	std::cout << "[startup] Creating CellManager (max cells: " << max_cells
		<< ", initial protozoa: " << CellManagerSettings::initial_protozoa << ")...\n";

	// Initialize the cell manager with the given window, world bounds, and body vector
	create_new_protozoa(CellManagerSettings::initial_protozoa, world_bounds);

	// Reserve space for birth and connection requests to avoid frequent reallocations
	constexpr size_t initial_request_capacity = 1000;

	cell_birth_requests.reserve(initial_request_capacity);
	connection_requests.reserve(initial_request_capacity);
	cell_death_requests_.reserve(initial_request_capacity);
	matter_death_requests_.reserve(initial_request_capacity);
	matter_birth_requests.reserve(initial_request_capacity);
	tendon_death_requests.reserve(initial_request_capacity);

	if (window == nullptr)
	{
		std::cerr << "[ERROR]: CellManager initialized with null window pointer.\n";
	}

	std::cout << "[startup] CellManager ready with " << all_cells_.size() << " cells.\n";
}


void CellManager::ensure_update_jobs_built()
{
	if (update_jobs_built_)
		return;

	int updating_threads = WorldSettings::updating_threads;

	updating_bodies_.clear();
	updating_bodies_.reserve(updating_threads);
	std::cout << "[startup] Building cell update jobs for " << updating_threads << " threads...\n";

	// For each of the threads
	for (int t = 0; t < (int)updating_threads; ++t)
	{
		updating_bodies_.emplace_back([this, t, updating_threads] {
			const int total_cells = current_total_cells_;
			if (total_cells == 0)
				return;

			const int chunk = std::max(1, (total_cells + (int)updating_threads - 1) / (int)updating_threads);
			const int begin = t * chunk;
			if (begin >= total_cells)
				return;
			const int end = std::min(begin + chunk, total_cells);

			for (int k = begin; k < end; ++k)
			{
				Cell* cell = all_cells_.at(all_cells_.occupied_list[k]);
				update_cell(cell);

			}});
	}

	thread_pool_.set_jobs(updating_bodies_);   // only ever called this once
	update_jobs_built_ = true;
	std::cout << "[startup] Cell update jobs ready.\n";
}

void CellManager::ensure_tendon_physics_jobs_built()
{
	if (tendon_physics_jobs_built_)
		return;

	const int updating_threads = WorldSettings::updating_threads;
	tendon_physics_jobs_.clear();
	tendon_physics_jobs_.reserve(updating_threads);

	for (int t = 0; t < updating_threads; ++t)
	{
		tendon_physics_jobs_.emplace_back([this, t, updating_threads] {
			const int total_tendons = current_total_tendons_;
			if (total_tendons == 0)
				return;

			const int chunk = std::max(1, (total_tendons + updating_threads - 1) / updating_threads);
			const int begin = t * chunk;
			if (begin >= total_tendons)
				return;
			const int end = std::min(begin + chunk, total_tendons);

			for (int k = begin; k < end; ++k)
				update_tendon_physics(tendons_for_physics_[k]);
		});
	}

	tendon_physics_jobs_built_ = true;
}


void CellManager::reset_cell_manager()
{
	cell_birth_requests.clear();
	connection_requests.clear();
	recent_lifetimes_.clear();
	distribution_.clear();
	
	protozoa_tracker_.deactivate();

	statistics_.reset();

	for (Cell* cell : all_cells_)
		bodies_->remove(cell->body_id_);
	all_cells_.clear();

	for (CellMatter* matter : all_cell_matter_)
		bodies_->remove(matter->body_id_);
	all_cell_matter_.clear();


	all_tendons_.clear();

	create_new_protozoa(CellManagerSettings::initial_protozoa, world_bounds_);
}

bool CellManager::has_cell_with_body_id(int body_id)
{
	for (Cell* cell : all_cells_)
	{
		if (cell->body_id_ == body_id)
			return true;
	}
	return false;
}

void CellManager::create_new_protozoa(int count, WorldBorder* spawn_area)
{
	// The cells we currently have act as seeds that allow us to build the protozoa
	for (int i = 0; i < count; i++)
	{
		sf::Vector2f pos = spawn_area->rand_pos();
		unsigned cell_count = Random::rand_range(2u, 8u);
		create_protozoa_from_pool(pos, cell_count, unsigned(cell_count * 1.5));
	}
	
}