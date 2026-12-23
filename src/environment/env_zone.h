#pragma once
// Environment objects as plain data: fixed size, so they copy straight into snapshots and saves.
#include <array>
#include <cstdint>
#include <type_traits>
#include <SFML/System/Vector2.hpp>

enum class EnvType : uint8_t { BlackHole, WhiteHole, Vortex, Gel, Slick, Radiation, Plasmid, Count };

enum EnvAffects : uint8_t { AffectCells = 1, AffectFood = 2, AffectMatter = 4, AffectAll = 7 };

struct EnvPlasmid { uint8_t gene = 0; float value = 0.f, sigma = 0.f; };

struct EnvZone
{
	uint32_t id = 0;                 // assigned by EnvState::add
	EnvType  type = EnvType::BlackHole;
	uint8_t  affects = AffectAll;
	bool     enabled = true;
	sf::Vector2f pos{};
	float radius = 1500.f;
	float strength = 0.05f;          // meaning depends on type, see env_types.h
	float falloff = 2.f;             // higher = weaker towards the edge
	float params[4]{};
	uint32_t events = 0;             // consumed / mutations / transfers
	uint8_t plasmid_count = 0;
	std::array<EnvPlasmid, 8> plasmids{};
};

struct EnvState
{
	static constexpr uint32_t capacity = 64;
	std::array<EnvZone, capacity> zones{};
	uint32_t count = 0;
	uint32_t next_id = 1;

	bool add(EnvZone zone)
	{
		if (count >= capacity)
			return false;
		zone.id = next_id++;
		zones[count++] = zone;
		return true;
	}

	EnvZone* find(const uint32_t id)
	{
		for (uint32_t i = 0; i < count; ++i)
			if (zones[i].id == id)
				return &zones[i];
		return nullptr;
	}

	void remove(const uint32_t id)
	{
		if (EnvZone* z = find(id))
			*z = zones[--count];
	}
};

static_assert(std::is_trivially_copyable_v<EnvState>);