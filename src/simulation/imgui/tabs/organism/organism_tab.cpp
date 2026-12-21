// Organism tab: top-level layout, selection bookkeeping and the "nothing selected" state.
// The panels themselves live in overview.cpp, cells_springs/ (list, details, mutation controls), energy/ and genomes/.
#include "organism_tab.h"

#include <algorithm>
#include <numeric>
#include <vector>

#include <managers/cell_manager/organism_tracker/organism_tracker.h>


#include <simulation/context/sim_command.h>
#include <simulation/context/sim_snapshot.h>
#include <Utils/Graphics/organism_overlay/organism_overlay.h>


namespace
{
	constexpr float k_overview_w = 240.f;

	// Fills `order` (display position -> tracker index), `rank` (tracker index -> display position) and the
	// ascending key list that goes with `order`. Entities are shown sorted by key so the numbering is stable.
	template <typename KeyOf>
	void build_ordering(const int count, KeyOf key_of, std::vector<int>& order, std::vector<int>& rank,
		std::vector<uint32_t>& sorted_keys)
	{
		order.resize(static_cast<size_t>(count));
		std::iota(order.begin(), order.end(), 0);
		std::stable_sort(order.begin(), order.end(), [&](const int a, const int b) { return key_of(a) < key_of(b); });

		rank.assign(static_cast<size_t>(count), 0);
		sorted_keys.resize(static_cast<size_t>(count));
		for (int k = 0; k < count; ++k)
		{
			rank[static_cast<size_t>(order[static_cast<size_t>(k)])] = k;
			sorted_keys[static_cast<size_t>(k)] = key_of(order[static_cast<size_t>(k)]);
		}
	}

	// Tracker index of the entity with `key`, or of the first entity when the key is unknown (or there are none: 0).
	int resolve_selection(const std::vector<int>& order, const std::vector<uint32_t>& sorted_keys, const uint32_t key)
	{
		if (order.empty())
			return 0;
		const int rank = key == k_no_key ? -1 : org_ui::index_of_sorted_key(sorted_keys, key);
		return order[static_cast<size_t>(std::max(rank, 0))];
	}
}

// ─────────────────────────────────────────────────────────────────────────────
//  Top-level draw
// ─────────────────────────────────────────────────────────────────────────────
void OrganismTab::draw(const SimSnapshot& snap, UiContext& ctx)
{
	const ProtozoaTracker& organism = snap.protozoa_tracker;

	if (organism.selected_id == -1)
	{
		push_highlight(ctx, k_no_key);   // clear the world-side circle
		m_sel_org_id_ = -1;
		draw_no_selection();
		return;
	}

	record_energy_history(snap);
	rebuild_ordering(organism);
	record_growth_history(organism);   // these two need the selection rebuild_ordering just resolved
	record_death_history(organism);

	ImGui::BeginChild("OV_panel", { k_overview_w, -1.f }, false);
	draw_overview(snap, ctx, organism);
	ImGui::EndChild();

	ImGui::SameLine();
	draw_organism_tabs(snap, ctx, organism);

	sync_selection(ctx, organism);   // after the UI, so clicks in any tab are captured
}

void OrganismTab::clear_selection(UiContext& ctx)
{
	push_highlight(ctx, k_no_key);
	m_sel_org_id_ = -1;
	OrganismOverlaySettings::focus_cell = -1;
}

void OrganismTab::draw_organism_tabs(const SimSnapshot& snap, UiContext& ctx, const ProtozoaTracker& organism)
{
	ImGui::BeginChild("TAB_panel", { -1.f, -1.f }, false);
	if (ImGui::BeginTabBar("##org_tabs"))
	{
		ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, { 6.f, 2.f });

		if (ImGui::BeginTabItem("Cells & Springs"))
		{
			draw_cells_springs_tab(ctx, organism);
			ImGui::SameLine();
			draw_mutation_controls(snap, ctx, organism);
			ImGui::EndTabItem();
		}
		if (ImGui::BeginTabItem("Energy")) { draw_energy_tab(ctx, snap);        ImGui::EndTabItem(); }
		if (ImGui::BeginTabItem("Genes")) { draw_genes_tab(ctx, organism);     ImGui::EndTabItem(); }
		if (ImGui::BeginTabItem("Brain")) { Brain();                           ImGui::EndTabItem(); }

		ImGui::PopStyleVar();
		ImGui::EndTabBar();
	}
	ImGui::EndChild();
}

void OrganismTab::draw_no_selection()
{
	const char* message = "No organism selected - click one in the world";
	ImGui::Spacing();
	ImGui::SetCursorPosX((ImGui::GetContentRegionAvail().x - ImGui::CalcTextSize(message).x) * 0.5f);
	ImGui::TextDisabled("%s", message);
}

// ─────────────────────────────────────────────────────────────────────────────
//  Selection stability: sort by ID, re-resolve the selected index from its stored key
// ─────────────────────────────────────────────────────────────────────────────
void OrganismTab::rebuild_ordering(const ProtozoaTracker& t)
{
	if (t.selected_id != m_sel_org_id_)
	{
		// a different cell of the same organism is not a new organism
		const bool same = org_ui::index_of_sorted_key(m_sorted_cell_keys_, static_cast<uint32_t>(t.selected_id)) >= 0;
		m_sel_org_id_ = t.selected_id;
		if (!same)
		{
			m_sel_spring_key_ = k_no_key;
			m_sel_is_spring_ = false;
		}
	}

	// a click in the world wins over the list
	const int focus = OrganismOverlaySettings::focus_cell;
	if (focus >= 0 && std::any_of(t.cells.begin(), t.cells.end(), [focus](const Cell& c) { return static_cast<int>(c.id_) == focus; }))
	{
		m_sel_cell_key_ = static_cast<uint32_t>(focus);
		m_sel_is_spring_ = false;
	}

	build_ordering(t.cell_count, [&](const int i) { return cell_key(t.cells[i]); },
		m_cell_order_, m_cell_rank_, m_sorted_cell_keys_);
	build_ordering(static_cast<int>(t.tendon_count), [&](const int i) { return spring_key(t.springs[i]); },
		m_spring_order_, m_spring_rank_, m_sorted_spring_keys_);

	m_sel_cell_idx_ = resolve_selection(m_cell_order_, m_sorted_cell_keys_, m_sel_cell_key_);
	m_sel_spring_idx_ = resolve_selection(m_spring_order_, m_sorted_spring_keys_, m_sel_spring_key_);
}

void OrganismTab::sync_selection(UiContext& ctx, const ProtozoaTracker& t)
{
	const int spring_count = static_cast<int>(t.tendon_count);
	if (t.cell_count > 0)
	{
		m_sel_cell_idx_ = std::clamp(m_sel_cell_idx_, 0, t.cell_count - 1);
		m_sel_cell_key_ = cell_key(t.cells[m_sel_cell_idx_]);
	}
	if (spring_count > 0)
	{
		m_sel_spring_idx_ = std::clamp(m_sel_spring_idx_, 0, spring_count - 1);
		m_sel_spring_key_ = spring_key(t.springs[m_sel_spring_idx_]);
	}
	push_highlight(ctx, (!m_sel_is_spring_ && t.cell_count > 0) ? m_sel_cell_key_ : k_no_key);

	OrganismOverlaySettings::focus_cell = (!m_sel_is_spring_ && t.cell_count > 0) ? static_cast<int>(m_sel_cell_key_) : -1;
}

void OrganismTab::push_highlight(UiContext& ctx, const uint32_t key)
{
	if (key == m_pushed_highlight_)
		return;   // only talk to the sim on change
	m_pushed_highlight_ = key;

	SimCommand cmd{ .section = CommandSection::CellManagerEvent, .type = CommandType::SetHighlightedCell };
	cmd.int_val = key == k_no_key ? -1 : static_cast<int>(key);
	ctx.push(cmd);
}

int OrganismTab::relative_cell_index(const uint32_t abs_id) const
{
	return org_ui::index_of_sorted_key(m_sorted_cell_keys_, abs_id);
}