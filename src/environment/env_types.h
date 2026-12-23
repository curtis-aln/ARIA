#pragma once
// One row per zone type; the tab builds its controls from this.
#include "env_zone.h"

struct EnvParam { const char* name; float min, max, def; bool toggle = false; };

struct EnvTypeInfo
{
	const char* name;
	const char* tip;
	const char* strength_name;
	const char* stat;               // label for EnvZone::events, or nullptr
	uint8_t r, g, b;
	float radius, strength, max_strength, falloff;
	std::array<EnvParam, 3> params; // unused entries have a null name
};

inline constexpr std::array<EnvTypeInfo, static_cast<size_t>(EnvType::Count)> k_env_types = { {
	{ "Black hole", "Pulls everything in; the core consumes it", "Pull", "Consumed", 150, 90, 220, 2500.f, 0.08f, 0.5f, 2.f,
		{ { { "Core size", 0.f, 0.5f, 0.1f },{ "Consume", 0.f, 1.f, 1.f, true },{ "Growth per meal", 0.f, 10.f, 1.f } } } },
	{ "White hole", "Repels everything", "Push", nullptr, 235, 240, 255, 2000.f, 0.08f, 0.5f, 2.f,{} },
	{ "Vortex", "Whirlpool", "Spin", nullptr, 70, 200, 220, 2000.f, 0.05f, 0.5f, 1.5f,
		{ { { "Inward pull", -1.f, 1.f, 0.3f } } } },
	{ "Gel", "Thick medium that slows everything", "Viscosity", nullptr, 210, 170, 70, 1500.f, 0.08f, 0.5f, 0.5f,{} },
	{ "Slick", "Cells can hardly grip", "Drag removed", nullptr, 110, 170, 255, 1500.f, 0.8f, 1.f, 0.5f,{} },
	{ "Radiation", "Randomly mutates nearby cells", "Hit chance", "Mutations", 120, 230, 80, 1500.f, 0.02f, 0.3f, 1.f,
		{ { { "Genes per hit", 1.f, 5.f, 1.f },{ "Damage per hit", 0.f, 0.2f, 0.01f } } } },
	{ "Plasmid cloud", "Passes genes between visitors", "Pickup chance", "Transfers", 240, 110, 170, 1500.f, 0.05f, 0.5f, 0.5f,
		{ { { "Uptake chance", 0.f, 0.5f, 0.02f } } } },
} };

inline const EnvTypeInfo& env_info(const EnvType type) { return k_env_types[static_cast<size_t>(type)]; }

inline EnvZone make_zone(const EnvType type, const sf::Vector2f pos)
{
	const EnvTypeInfo& info = env_info(type);
	EnvZone z;
	z.type = type;
	z.pos = pos;
	z.radius = info.radius;
	z.strength = info.strength;
	z.falloff = info.falloff;
	for (size_t i = 0; i < info.params.size(); ++i)
		z.params[i] = info.params[i].def;
	return z;
}