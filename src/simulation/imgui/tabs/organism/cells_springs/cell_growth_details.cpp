// Cell detail: "Growth" sub-tab. Left-hand panel; the plots for it live in cell_growth_plot.cpp.
#include "growth_ui_common.h"
#include <entities/genome/gene_info.h>


using namespace growth_ui;

namespace
{
	// ── Header: title on the left, status pill on the right ──────────────────
	void draw_status_header(const View& v)
	{
		const Status status = status_of(v);
		const ImVec2 line = ImGui::GetCursorScreenPos();
		const ImVec2 pill_right_mid = { line.x + ImGui::GetContentRegionAvail().x, line.y + ImGui::GetTextLineHeight() * 0.5f };
		draw_pill(ImGui::GetWindowDrawList(), pill_right_mid, status.text, status.color);

		ImGui::TextDisabled("Cell growth");
		ImGui::Spacing();
	}

	// ── Progress: mass and ceiling against the plateau, rate against where it started ──
	void draw_progress_bars(const View& v)
	{
		stat_bar("Mass", v.mass, v.bar_scale, col_mass, 0.f, "%.1f / %.1f");
		stat_bar("Ceiling", v.ceiling, v.bar_scale, col_ceiling, 0.f, "%.1f / %.1f");
		stat_bar("Rate", v.rate, v.initial_rate, col_ceiling, 0.f, "%.4f / %.4f");
		ImGui::Spacing();

		TileSpec ticks_left = std::isfinite(v.ticks_to_plateau)
			? make_tile("ticks left", k_en_col_dim, "%.0f", v.ticks_to_plateau)
			: make_tile("ticks left", k_en_col_warn, "never");
		draw_tile_row({
			make_tile("radius", col_mass, "%.0f", v.radius),
			make_tile("ceiling gap", col_ceiling, "%+.2f", v.ceiling - v.mass),
			ticks_left });
	}

	// ── Last tick: the three things growth is the minimum of, with the winner marked ──
	void draw_last_tick(const View& v)
	{
		section("Last tick");

		const auto input_row = [&](const char* name, const growth::Limiter owner, const char* fmt, const float value)
			{
				const bool binding = v.tick.limiter == owner;
				row(name, binding ? limiter_color(owner) : ImGui::GetStyleColorVec4(ImGuiCol_Text), fmt, value);
				if (binding)
				{
					ImGui::SameLine();
					ImGui::TextColored(limiter_color(owner), "<- limiting");
				}
			};

		input_row("Ceiling gap", growth::Limiter::Ceiling, "%.3f", v.tick.wanted);
		input_row("Rate cap", growth::Limiter::RateCap, "%.3f", v.rate_cap);
		input_row("Affordable", growth::Limiter::Energy, "%.1f", v.tick.affordable);
		row("Gained", "%+.4f mass (%.4f energy)", v.tick.delta_mass, v.tick.delta_mass * v.cost_per_mass);
	}

	// ── Schedule: where the ceiling is heading ───────────────────────────────
	void draw_schedule(const Cell& c, const View& v)
	{
		section("Schedule");

		row("Rate decay", "%.3g / tick", v.decay);
		if (v.ticks_to_plateau <= 0.f)
			row("Plateau", "reached");
		else if (std::isfinite(v.ticks_to_plateau))
			row("Plateau", "in %.0f ticks (age %.0f)", v.ticks_to_plateau, static_cast<float>(c.internal_clock_) + v.ticks_to_plateau);
		else
			row("Plateau", k_en_col_warn, "never (decay is 0)");

		if (std::isfinite(v.plateau_mass))
			row("Final mass", "%.1f (radius %.0f)", v.plateau_mass, v.plateau_radius);
	}

	// ── Limiter share: how the recorded ticks split between the four limiters ──
	void draw_limiter_share(const GrowthHistory& history)
	{
		char title[48];
		std::snprintf(title, sizeof title, "What limited growth (%d samples)", history.size());
		section(title);

		constexpr growth::Limiter order[] = { growth::Limiter::Ceiling, growth::Limiter::RateCap, growth::Limiter::Energy, growth::Limiter::Idle };
		constexpr float height = 10.f;

		const auto counts = history.limiter_counts();
		const float total = static_cast<float>(history.size());
		const float width = ImGui::GetContentRegionAvail().x;
		const ImVec2 p0 = ImGui::GetCursorScreenPos(), p1 = { p0.x + width, p0.y + height };
		ImGui::Dummy({ width, height });

		ImDrawList* draw_list = ImGui::GetWindowDrawList();
		draw_list->AddRectFilled(p0, p1, IM_COL32(26, 28, 34, 255), 3.f);
		float x = p0.x;
		for (const growth::Limiter limiter : order)
		{
			const float segment = total > 0.f ? width * static_cast<float>(counts[static_cast<size_t>(limiter)]) / total : 0.f;
			if (segment <= 0.f)
				continue;
			draw_list->AddRectFilled({ x, p0.y }, { x + segment, p1.y }, col32(limiter_color(limiter), 0.85f));
			x += segment;
		}

		if (hover_rect(p0, p1) && total > 0.f)
		{
			ImGui::BeginTooltip();
			for (const growth::Limiter limiter : order)
				ImGui::TextColored(limiter_color(limiter), "%-12s %3.0f%%", limiter_name(limiter),
					100.f * static_cast<float>(counts[static_cast<size_t>(limiter)]) / total);
			ImGui::TextDisabled("Sampled while this cell was selected");
			ImGui::EndTooltip();
		}
	}

	// ── Energy: what growth has cost, and whether capacities follow the body ──
	void draw_energy_section(const View& v)
	{
		section("Energy");

		const float mass_built = v.cost_per_mass > 0.f ? v.invested_energy / v.cost_per_mass : 0.f;
		row("Invested", "%.1f (= %.1f mass)", v.invested_energy, mass_built);

		if (v.capacity_stale)
			row("Capacity", k_en_col_bad, "STALE: %.0f vs %.0f", v.max_energy, v.expected_max_energy);
		else
			row("Capacity", k_en_col_good, "follows body mass (%.0f)", v.max_energy);
		ImGui::SetItemTooltip("Max energy, integrity and nutrients should equal body mass times their per-mass constants.\n"
			"STALE means they were last computed from a different mass than the body has now.");
	}

	// ── Genes: read-only, with their limits ──────────────────────────────────
	template <size_t Gene>
	void gene_row(const Cell& c)
	{
		const Range limits = c.limits<Gene>();
		const GeneInfo& info = k_cell_gene_info[Gene];
		row(info.name, "%.4g  [%.3g - %.3g]", c.get<Gene>(), limits.min, limits.max);
		ImGui::SetItemTooltip("%s", info.tip);
	}

	void draw_growth_genes(const Cell& c)
	{
		section("Genes");
		gene_row<CellGenome::Mass>(c);
		gene_row<CellGenome::InitialGrowthRate>(c);
		gene_row<CellGenome::GrowthDecay>(c);
	}
}

// ── Cell detail: "Growth" sub-tab: growth schedule and what is limiting it ──
void OrganismTab::draw_cell_detail_growth_tab(const Cell& c, const Body& body)
{
	const View view = make_view(c, body);

	draw_status_header(view);
	draw_progress_bars(view);
	draw_last_tick(view);
	draw_schedule(c, view);
	draw_limiter_share(m_growth_history_);
	draw_energy_section(view);
	draw_growth_genes(c);
}
