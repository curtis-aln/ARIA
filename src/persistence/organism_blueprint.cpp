#include "organism_blueprint.h"
#include <entities/body/body.h>
#include <entities/genome/gene_info.h>
#include <toml++/toml.hpp>
#include <fstream>

namespace
{
	constexpr int k_version = 1;

	template <size_t N, typename Genome>
	std::array<GeneData, N> read_genome(const Genome& genome)
	{
		std::array<GeneData, N> out{};
		for (size_t i = 0; i < N; ++i)
			out[i] = { genome.gene_value(i), genome.gene_mutation_strength(i) };
		return out;
	}

	// genes are stored by name: name = [value, sigma]
	template <size_t N, typename Info>
	toml::table genes_to_toml(const std::array<GeneData, N>& genes, const Info& info)
	{
		toml::table t;
		for (size_t i = 0; i < N; ++i)
			t.insert_or_assign(info[i].name, toml::array{ genes[i].value, genes[i].sigma });
		return t;
	}

	template <size_t N, typename Info>
	std::array<GeneData, N> genes_from_toml(const toml::table* t, const Info& info)
	{
		std::array<GeneData, N> out{};
		if (!t)
			return out;
		for (size_t i = 0; i < N; ++i)
			if (const toml::array* pair = (*t)[info[i].name].as_array(); pair && pair->size() == 2)
				out[i] = { (*pair)[0].value_or(-1.f), (*pair)[1].value_or(-1.f) };
		return out;
	}
}

OrganismBlueprint make_blueprint(const ProtozoaTracker& t)
{
	OrganismBlueprint bp;
	for (size_t i = 0; i < t.cells.size() && i < t.bodies.size(); ++i)
	{
		const Cell& c = t.cells[i];
		bp.cells.push_back({ t.bodies[i].get_pos() - t.position, c.generation(), c.tendon_genome.generation(),
			read_genome<CellGenome::gene_count>(c), read_genome<TendonGenome::gene_count>(c.tendon_genome), t.bodies[i].get_radius() });
	}

	const auto index_of = [&](const uint32_t id)
		{
			for (size_t i = 0; i < bp.cells.size(); ++i)
				if (t.cells[i].id_ == id)
					return static_cast<int>(i);
			return -1;
		};
	for (const Tendon& s : t.springs)
	{
		const int a = index_of(s.cell_A_id), b = index_of(s.cell_B_id);
		if (a >= 0 && b >= 0)
			bp.springs.push_back({ a, b, s.genome.generation(), read_genome<TendonGenome::gene_count>(s.genome) });
	}
	return bp;
}

bool save_blueprint(const OrganismBlueprint& bp, const std::filesystem::path& path)
{
	toml::array cells, springs;
	for (const BlueprintCell& c : bp.cells)
		cells.push_back(toml::table{
			{ "x", c.offset.x },{ "y", c.offset.y },{ "radius", c.radius },
			{ "generation", static_cast<int64_t>(c.generation) },
			{ "tendon_generation", static_cast<int64_t>(c.tendon_generation) },
			{ "genes", genes_to_toml(c.genes, k_cell_gene_info) },
			{ "tendon_genes", genes_to_toml(c.tendon_genes, k_tendon_gene_info) } });
	for (const BlueprintSpring& s : bp.springs)
		springs.push_back(toml::table{
			{ "a", s.a },{ "b", s.b },
			{ "generation", static_cast<int64_t>(s.generation) },
			{ "genes", genes_to_toml(s.genes, k_tendon_gene_info) } });

	std::error_code ec;
	std::filesystem::create_directories(path.parent_path(), ec);
	std::ofstream file(path);
	file << toml::table{ { "version", k_version },{ "cells", std::move(cells) },{ "springs", std::move(springs) } };
	return file.good();
}

std::optional<OrganismBlueprint> load_blueprint(const std::filesystem::path& path)
{
	toml::table root;
	try { root = toml::parse_file(path.string()); }
	catch (const toml::parse_error&) { return std::nullopt; }

	const toml::array* cells = root["cells"].as_array();
	if (root["version"].value_or(0) != k_version || !cells || cells->empty())
		return std::nullopt;

	OrganismBlueprint bp;
	for (const toml::node& node : *cells)
	{
		const toml::table* c = node.as_table();
		if (!c)
			return std::nullopt;
		bp.cells.push_back({ { (*c)["x"].value_or(0.f), (*c)["y"].value_or(0.f) },
			(*c)["generation"].value_or(0u), (*c)["tendon_generation"].value_or(0u),
			genes_from_toml<CellGenome::gene_count>((*c)["genes"].as_table(), k_cell_gene_info),
			genes_from_toml<TendonGenome::gene_count>((*c)["tendon_genes"].as_table(), k_tendon_gene_info),
			(*c)["radius"].value_or(0.f) });
	}

	if (const toml::array* springs = root["springs"].as_array())
		for (const toml::node& node : *springs)
		{
			const toml::table* s = node.as_table();
			if (!s)
				return std::nullopt;
			const int a = (*s)["a"].value_or(-1), b = (*s)["b"].value_or(-1);
			const int n = static_cast<int>(bp.cells.size());
			if (a < 0 || b < 0 || a >= n || b >= n || a == b)
				return std::nullopt;
			bp.springs.push_back({ a, b, (*s)["generation"].value_or(0u),
				genes_from_toml<TendonGenome::gene_count>((*s)["genes"].as_table(), k_tendon_gene_info) });
		}
	return bp;
}