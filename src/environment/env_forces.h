#pragma once
#include "env_zone.h"
#include <entities/body/body.h>
#include <Utils/o_vec/o_vector.hpp>
#include <cmath>

// Acceleration one zone gives to something at pos. Zero outside the radius.
inline sf::Vector2f zone_acceleration(const EnvZone& z, const sf::Vector2f pos)
{
	const sf::Vector2f d = z.pos - pos;
	const float d2 = d.x * d.x + d.y * d.y;
	const float r2 = z.radius * z.radius;
	if (d2 >= r2 || d2 < 1.f)
		return {};

	const float w = std::pow(1.f - d2 / r2, z.falloff) * z.strength;
	const sf::Vector2f in = d / std::sqrt(d2);   // unit vector towards the centre

	switch (z.type)
	{
	case EnvType::BlackHole: return in * w;
	case EnvType::WhiteHole: return in * -w;
	case EnvType::Vortex:    return sf::Vector2f{ -in.y, in.x } * w + in * (w * z.params[0]);
	}
	return {};
}

// Call once per pool (cells, food, matter) each tick, before physics integrates.
template <typename T>
void apply_env_forces(const EnvState& env, const o_vector<T>& items, o_vector<Body>& bodies, const EnvAffects kind)
{
	std::array<const EnvZone*, EnvState::capacity> active{};
	uint32_t n = 0;
	for (uint32_t i = 0; i < env.count; ++i)
		if (env.zones[i].enabled && (env.zones[i].affects & kind))
			active[n++] = &env.zones[i];
	if (n == 0)
		return;

	for (const T* item : items)
	{
		Body* body = bodies.at(item->body_id_);
		sf::Vector2f total{};
		for (uint32_t i = 0; i < n; ++i)
			total += zone_acceleration(*active[i], body->get_pos());
		body->apply_acceleration(total);
	}
}