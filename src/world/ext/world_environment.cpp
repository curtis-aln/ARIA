#include "../world.h"
#include <environment/env_forces.h>
#include <Utils/random/random.h>
#include <algorithm>
#include <cmath>
#include <vector>

namespace
{
	constexpr int k_effect_interval = 8;   // ticks between radiation / plasmid rolls, per cell

	float roll() { return Random::rand01_float(); }
	size_t pick(const size_t n) { return Random::rand_range(size_t(0), n - 1); }

	void irradiate(Cell& cell, EnvZone& z, const float w)
	{
		if (roll() >= z.strength * w)
			return;
		for (int i = 0; i < static_cast<int>(z.params[0]); ++i)
		{
			if (roll() < 0.5f)
				cell.mutate_gene(pick(CellGenome::gene_count));
			else
				cell.tendon_genome.mutate_gene(pick(TendonGenome::gene_count));
		}
		if (!cell.immortal_)
			cell.change_integrity(-z.params[1] * cell.max_integrity);
		++z.events;
	}

	void exchange_plasmid(Cell& cell, EnvZone& z, const float w)
	{
		if (roll() < z.strength * w)   // leave a copy of one gene behind
		{
			const size_t gene = pick(CellGenome::gene_count);
			const size_t slot = z.plasmid_count < z.plasmids.size() ? z.plasmid_count++ : pick(z.plasmids.size());
			z.plasmids[slot] = { static_cast<uint8_t>(gene), cell.gene_value(gene), cell.gene_mutation_strength(gene) };
		}
		if (z.plasmid_count > 0 && roll() < z.params[0] * w)
		{
			const EnvPlasmid& p = z.plasmids[pick(z.plasmid_count)];
			cell.set_gene(p.gene, p.value, p.sigma);
			++z.events;
		}
	}
}

void World::update_environment()
{
	if (env_.count == 0)
		return;

	std::vector<int> eaten_food, eaten_matter;

	// Runs every zone over one pool. Returns through `eaten` / `extra` what differs per pool.
	const auto apply = [&](auto& pool, const EnvAffects kind, auto&& extra)
		{
			for (auto* item : pool)
			{
				Body* body = bodies_.at(item->body_id_);
				const sf::Vector2f pos = body->get_pos();
				for (uint32_t i = 0; i < env_.count; ++i)
				{
					EnvZone& z = env_.zones[i];
					if (!z.enabled || !(z.affects & kind))
						continue;
					const sf::Vector2f d = z.pos - pos;
					const float d2 = d.x * d.x + d.y * d.y;
					if (d2 >= z.radius * z.radius)
						continue;

					const bool is_force = z.type <= EnvType::Vortex;
					if (is_force)
						body->apply_acceleration(zone_acceleration(z, pos));
					const float w = is_force ? 0.f : std::pow(1.f - d2 / (z.radius * z.radius), z.falloff);

					if (z.type == EnvType::Gel)
						body->set_vel(body->get_vel() * (1.f - std::min(z.strength * w, 1.f)));

					const float core = z.radius * z.params[0];
					const bool swallowed = z.type == EnvType::BlackHole && z.params[1] > 0.5f && d2 < core * core;
					extra(item, z, w, swallowed);
				}
			}
		};
	const auto feed = [](EnvZone& z)
		{
			++z.events;
			z.radius = std::min(z.radius + z.params[2], 20000.f);
		};

	apply(cell_manager_.get_all_cells(), AffectCells, [&](Cell* cell, EnvZone& z, const float w, const bool swallowed)
		{
			if (swallowed && cell->is_alive() && !cell->immortal_)
			{
				cell->kill();
				feed(z);
			}
			else if (z.type == EnvType::Slick)
				cell->env_drag_scale_ *= 1.f - std::min(z.strength * w, 1.f);
			else if ((tick_count_ + static_cast<int>(cell->id_)) % k_effect_interval == 0)
			{
				if (z.type == EnvType::Radiation) irradiate(*cell, z, w);
				else if (z.type == EnvType::Plasmid) exchange_plasmid(*cell, z, w);
			}
		});

	apply(food_manager_.get_food_vector(), AffectFood, [&](Food* food, EnvZone& z, float, const bool swallowed)
		{
			const int id = static_cast<int>(food->id_);
			if (swallowed && (eaten_food.empty() || eaten_food.back() != id))
			{
				eaten_food.push_back(id);
				feed(z);
			}
		});

	apply(cell_manager_.get_all_cell_matter(), AffectMatter, [&](CellMatter* matter, EnvZone& z, float, const bool swallowed)
		{
			const int id = static_cast<int>(matter->id_);
			if (swallowed && (eaten_matter.empty() || eaten_matter.back() != id))
			{
				eaten_matter.push_back(id);
				feed(z);
			}
		});

	// radiation also mutates living tendons, judged by their midpoint
	auto& cells = cell_manager_.get_all_cells();
	for (Tendon* tendon : cell_manager_.get_all_tendons())
	{
		if (tendon->is_tendon_broken() ||
			(tick_count_ + static_cast<int>(tendon->id_)) % k_effect_interval != 0)
			continue;

		const Body* a = bodies_.at(cells.at(tendon->cell_A_id)->body_id_);
		const Body* b = bodies_.at(cells.at(tendon->cell_B_id)->body_id_);
		const sf::Vector2f mid = (a->get_pos() + b->get_pos()) * 0.5f;

		for (uint32_t i = 0; i < env_.count; ++i)
		{
			EnvZone& z = env_.zones[i];
			if (!z.enabled || z.type != EnvType::Radiation || !(z.affects & AffectCells))
				continue;

			const sf::Vector2f d = z.pos - mid;
			const float d2 = d.x * d.x + d.y * d.y;
			const float r2 = z.radius * z.radius;
			if (d2 >= r2 || roll() >= z.strength * std::pow(1.f - d2 / r2, z.falloff))
				continue;

			for (int g = 0; g < static_cast<int>(z.params[0]); ++g)
				tendon->genome.mutate_gene(pick(TendonGenome::gene_count));
			++z.events;
		}
	}


	// remove only after iterating
	for (const int id : eaten_food)
		food_manager_.remove_food(id);
	for (const int id : eaten_matter)
		cell_manager_.consume_matter(id);
}

void World::handle_env_command(const SimCommand& cmd)
{
	switch (cmd.type)
	{
	case CommandType::AddZone:    env_.add(cmd.zone); break;
	case CommandType::RemoveZone: env_.remove(cmd.zone.id); break;
	case CommandType::ClearZones: env_.count = 0; break;
	case CommandType::UpdateZone:
		if (EnvZone* z = env_.find(cmd.zone.id))
		{
			EnvZone next = cmd.zone;   // the sim keeps its own running data
			next.events = z->events;
			next.plasmid_count = z->plasmid_count;
			next.plasmids = z->plasmids;
			*z = next;
		}
		break;
	default: break;
	}
}