#pragma once
#include <atomic>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <vector>

class World;

struct WorldPoint { float x = 0.f, y = 0.f; uint32_t is_cell = 0; };

struct WorldInfo   // what the UI can read without loading the world
{
	float radius = 0.f;
	int64_t iterations = 0, tick = 0;
	uint32_t cells = 0, springs = 0, food = 0, matter = 0;
	std::vector<WorldPoint> points;
};

// save / load run on the sim thread (between ticks); peek is safe anywhere.
struct WorldSerializer
{
	static bool save(World& world, const std::filesystem::path& path);
	static bool load(World& world, const std::filesystem::path& path);
	static std::optional<WorldInfo> peek(const std::filesystem::path& path);

	inline static std::atomic<int> done{ 0 };        // bumps after every save or load
	inline static std::atomic<bool> last_ok{ true };
};