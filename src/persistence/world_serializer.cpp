#include "world_serializer.h"
#include <world/world.h>
#include <algorithm>
#include <fstream>
#include <type_traits>

namespace
{
	constexpr uint32_t k_magic = 0x41495241;   // "ARIA"
	constexpr uint32_t k_version = 2;
	constexpr uint32_t k_max_items = 2'000'000; // guards against a corrupt file
	constexpr size_t k_max_points = 6000;

	// any change to these sizes means an old file no longer matches the structs
	constexpr uint32_t k_layout[5] = { sizeof(Body), sizeof(Cell), sizeof(Tendon), sizeof(Food), sizeof(CellMatter) };

	template <typename T>
	void put(std::ostream& out, const T& v)
	{
		static_assert(std::is_trivially_copyable_v<T>);
		out.write(reinterpret_cast<const char*>(&v), sizeof(T));
	}

	template <typename T>
	bool get(std::istream& in, T& v)
	{
		static_assert(std::is_trivially_copyable_v<T>);
		return static_cast<bool>(in.read(reinterpret_cast<char*>(&v), sizeof(T)));
	}

	template <typename T>
	void put_vec(std::ostream& out, const std::vector<T>& v)
	{
		static_assert(std::is_trivially_copyable_v<T>);
		put(out, static_cast<uint32_t>(v.size()));
		out.write(reinterpret_cast<const char*>(v.data()), static_cast<std::streamsize>(v.size() * sizeof(T)));
	}

	template <typename T>
	bool get_vec(std::istream& in, std::vector<T>& v)
	{
		static_assert(std::is_trivially_copyable_v<T>);
		uint32_t n = 0;
		if (!get(in, n) || n > k_max_items)
			return false;
		v.resize(n);
		return static_cast<bool>(in.read(reinterpret_cast<char*>(v.data()), static_cast<std::streamsize>(n * sizeof(T))));
	}

	template <typename T>
	void put_pool(std::ostream& out, const o_vector<T>& p)
	{
		put_vec(out, p.raw_object_store_);
		put_vec(out, std::vector<uint8_t>(p.active_.begin(), p.active_.end()));
		put_vec(out, p.all_object_indexes_);
		put_vec(out, p.free_list);
		put_vec(out, p.occupied_list);
		put_vec(out, p.occupied_pos);
		put(out, p.array_size);
		put(out, p.active_objs);
		put(out, p.free_count);
		put(out, p.occupied_count);
	}

	template <typename T>
	bool get_pool(std::istream& in, o_vector<T>& p)
	{
		std::vector<uint8_t> active;
		if (!get_vec(in, p.raw_object_store_) || !get_vec(in, active) || !get_vec(in, p.all_object_indexes_)
			|| !get_vec(in, p.free_list) || !get_vec(in, p.occupied_list) || !get_vec(in, p.occupied_pos)
			|| !get(in, p.array_size) || !get(in, p.active_objs) || !get(in, p.free_count) || !get(in, p.occupied_count))
			return false;
		p.active_.assign(active.begin(), active.end());
		return p.array_size == p.raw_object_store_.size() && p.occupied_count == p.active_objs
			&& static_cast<size_t>(p.occupied_count) <= p.occupied_list.size();
	}

	bool get_info(std::istream& in, WorldInfo& info)
	{
		uint32_t magic = 0, version = 0, layout[5]{};
		if (!get(in, magic) || !get(in, version) || !get(in, layout) || magic != k_magic || version != k_version
			|| !std::equal(layout, layout + 5, k_layout))
			return false;
		return get(in, info.radius) && get(in, info.iterations) && get(in, info.tick) && get(in, info.cells)
			&& get(in, info.springs) && get(in, info.food) && get(in, info.matter) && get_vec(in, info.points);
	}
}

std::optional<WorldInfo> WorldSerializer::peek(const std::filesystem::path& path)
{
	std::ifstream in(path, std::ios::binary);
	WorldInfo info;
	if (!get_info(in, info))
		return std::nullopt;
	return info;
}

bool WorldSerializer::save(World& world, const std::filesystem::path& path)
{
	CellManager& cm = world.cell_manager_;
	auto& food = world.food_manager_.get_food_vector();

	std::vector<WorldPoint> points;
	const auto sample = [&](const auto& pool, const uint32_t is_cell, const size_t limit)
		{
			const size_t stride = std::max<size_t>(1, (pool.size() + limit - 1) / limit);
			size_t i = 0;
			for (const auto* item : pool)
				if (i++ % stride == 0)
				{
					const sf::Vector2f p = world.bodies_.at(item->body_id_)->get_pos();
					points.push_back({ p.x, p.y, is_cell });
				}
		};
	sample(food, 0, k_max_points / 2);
	sample(cm.all_cells_, 1, k_max_points / 2);

	// write beside the target then rename, so a failed save never leaves half a file
	std::error_code ec;
	std::filesystem::create_directories(path.parent_path(), ec);
	std::filesystem::path temp = path;
	temp += ".tmp";
	{
		std::ofstream out(temp, std::ios::binary);
		put(out, k_magic);
		put(out, k_version);
		put(out, k_layout);
		put(out, static_cast<float>(WorldSettings::bounds_radius));
		put(out, static_cast<int64_t>(world.statistics_.iterations_));
		put(out, static_cast<int64_t>(world.tick_count_));
		put(out, static_cast<uint32_t>(cm.all_cells_.size()));
		put(out, static_cast<uint32_t>(cm.all_tendons_.size()));
		put(out, static_cast<uint32_t>(food.size()));
		put(out, static_cast<uint32_t>(cm.all_cell_matter_.size()));
		put_vec(out, points);

		put_pool(out, world.bodies_);
		put_pool(out, cm.all_cells_);
		put_pool(out, cm.all_tendons_);
		put_pool(out, cm.all_cell_matter_);
		put_pool(out, food);
		put(out, world.env_);

		if (!out.flush())
			return false;
	}
	std::filesystem::rename(temp, path, ec);
	return !ec;
}

bool WorldSerializer::load(World& world, const std::filesystem::path& path)
{
	std::ifstream in(path, std::ios::binary);
	WorldInfo info;
	CellManager& cm = world.cell_manager_;
	auto& food = world.food_manager_.get_food_vector();

	// the grids are sized at startup, and the limits come from the settings file
	if (!get_info(in, info) || info.radius != static_cast<float>(WorldSettings::bounds_radius)
		|| info.cells > CellManagerSettings::max_cells || info.food > static_cast<uint32_t>(FoodManagerSettings::max_food))
		return false;

	// read everything into spares first, so a bad file leaves the current world alone
	o_vector<Body> bodies{ world.bodies_.raw_object_store_.capacity() };
	o_vector<Cell> cells{ cm.all_cells_.raw_object_store_.capacity() };
	o_vector<Tendon> tendons{ cm.all_tendons_.raw_object_store_.capacity() };
	o_vector<CellMatter> matter{ cm.all_cell_matter_.raw_object_store_.capacity() };
	o_vector<Food> loaded_food{ food.raw_object_store_.capacity() };
	if (!get_pool(in, bodies) || !get_pool(in, cells) || !get_pool(in, tendons) || !get_pool(in, matter)
		|| !get_pool(in, loaded_food))
		return false;

	EnvState env;
	if (!get(in, env)) return false;

	world.env_ = env;

	world.bodies_ = std::move(bodies);
	cm.all_cells_ = std::move(cells);
	cm.all_tendons_ = std::move(tendons);
	cm.all_cell_matter_ = std::move(matter);
	food = std::move(loaded_food);

	// drop anything that referred to the old world
	cm.cell_birth_requests.clear();
	cm.matter_birth_requests.clear();
	cm.connection_requests.clear();
	cm.tendon_death_requests.clear();
	cm.cell_death_requests_.clear();
	cm.matter_death_requests_.clear();
	cm.recent_lifetimes_.clear();
	cm.recent_lifetimes_sum_ = 0.f;
	cm.statistics_.reset();
	cm.protozoa_tracker_.deactivate();
	cm.extinction_event = false;
	world.selection_ = {};
	world.m_history_.reset();
	world.tick_count_ = static_cast<int>(info.tick);
	world.statistics_.iterations_ = static_cast<decltype(world.statistics_.iterations_)>(info.iterations);
	return true;
}