// Energy tab: Cells card. Per-cell state cards or a heat-strip, sorting, click to select.
#include "../organism_tab.h"
#include <algorithm>
#include <cstdio>
#include <iterator>
#include <numeric>
#include <vector>

using namespace org_ui;

namespace
{
	constexpr float  k_strip_gap = 3.f;
	constexpr float  k_sort_combo_w = 108.f;
	constexpr float  k_view_combo_w = 64.f;
	constexpr ImVec4 k_card_label_color = { 0.85f, 0.87f, 0.92f, 1.f };

	// The int members behind the combo boxes use these values.
	enum class CellMetric { Energy, Nutrients, Integrity };
	enum class CellSort { Index, EnergyLow, IntegrityLow, FoodHigh };
	enum class CellView { Auto, Cards, Strip };

	const char* const k_sort_labels[] = { "Index", "Energy (low)", "Integrity (low)", "Food (high)" };
	const char* const k_view_labels[] = { "Auto", "Cards", "Strip" };

	ImU32 white(const float alpha) { return col32({ 1.f, 1.f, 1.f, 1.f }, alpha); }

	// ── Cell state ───────────────────────────────────────────────────────────
	enum class CellState { Ok, Starving, Damaged, Ready, Digesting, Immortal };

	struct StateInfo { const char* tag; const char* name; ImVec4 color; };

	StateInfo state_info(const CellState state)
	{
		switch (state)
		{
		case CellState::Starving:  return { "STARVE", "Starving",  k_en_state_starving };
		case CellState::Damaged:   return { "HURT",   "Damaged",   k_en_state_damaged };
		case CellState::Ready:     return { "READY",  "Ready",     k_en_state_ready };
		case CellState::Digesting: return { "DIGEST", "Digesting", k_en_state_digesting };
		case CellState::Immortal:  return { "IMM",    "Immortal",  k_en_state_immortal };
		default:                   return { "OK",     "Healthy",   k_en_state_ok };
		}
	}

	CellState classify(const Cell& c)
	{
		if (safe_frac(c.get_energy(), c.max_energy) < k_starve_frac)          return CellState::Starving;
		if (safe_frac(c.get_integrity(), c.max_integrity) < k_damaged_frac)   return CellState::Damaged;
		if (c.should_reproduce())                                             return CellState::Ready;
		if (c.total_food_eaten_ > 0 && static_cast<float>(c.time_since_last_ate_) < CellSettings::digestive_time)
			return CellState::Digesting;
		if (c.immortal_)                                                      return CellState::Immortal;
		return CellState::Ok;
	}

	// ── The three tracked quantities ─────────────────────────────────────────
	float metric_fraction(const Cell& c, const CellMetric metric)
	{
		switch (metric)
		{
		case CellMetric::Energy:    return safe_frac(c.get_energy(), c.max_energy);
		case CellMetric::Nutrients: return safe_frac(c.nutrients_, c.max_nutrients);
		default:                    return safe_frac(c.get_integrity(), c.max_integrity);
		}
	}

	// Where reproduction kicks in, as a fraction of the cell's maximum
	float metric_threshold(const Cell& c, const CellMetric metric)
	{
		switch (metric)
		{
		case CellMetric::Energy:    return safe_frac(c.energy_threshold(), c.max_energy);
		case CellMetric::Nutrients: return safe_frac(c.nutrients_threshold(), c.max_nutrients);
		default:                    return safe_frac(c.integrity_threshold(), c.max_integrity);
		}
	}

	ImVec4 metric_color(const CellMetric metric, const float fraction)
	{
		switch (metric)
		{
		case CellMetric::Energy:    return fraction_color(fraction);
		case CellMetric::Nutrients: return k_en_col_nutrients;
		default:                    return k_en_col_integrity;
		}
	}

	// ── Drawing ──────────────────────────────────────────────────────────────
	struct ItemHit { ImVec2 min, max; bool clicked, hovered; };

	// Reserves an invisible button of `size` and reports where it is and how the mouse treats it.
	ItemHit place_item(const int id, const ImVec2 size)
	{
		ImGui::PushID(id);
		ImGui::InvisibleButton("##item", size);
		ImGui::PopID();
		return { ImGui::GetItemRectMin(), ImGui::GetItemRectMax(), ImGui::IsItemClicked(), ImGui::IsItemHovered() };
	}

	void draw_cell_tooltip(const int label, const Cell& c, const CellState state)
	{
		const StateInfo info = state_info(state);
		ImGui::BeginTooltip();
		ImGui::TextColored(info.color, "C%d  %s", label, info.name);
		ImGui::Separator();
		ImGui::Text("Energy     %.2f / %.0f   (repro %.0f)", c.get_energy(), c.max_energy, c.energy_threshold());
		ImGui::Text("Nutrients  %.2f / %.0f   (repro %.0f)", c.nutrients_, c.max_nutrients, c.nutrients_threshold());
		ImGui::Text("Integrity  %.2f / %.0f   (repro %.0f)", c.get_integrity(), c.max_integrity, c.integrity_threshold());
		ImGui::Text("Ate %u  (%u fr ago)", static_cast<unsigned>(c.total_food_eaten_), static_cast<unsigned>(c.time_since_last_ate_));
		ImGui::Text("dE %+.3f   dI %+.3f", c.delta_energy, c.delta_integrity);
		ImGui::TextDisabled("click to select");
		ImGui::EndTooltip();
	}

	// One thin bar of a card: track, fill, and a tick at the reproduction threshold.
	void draw_card_bar(ImDrawList* dl, const float left, const float right, const float y,
		const float fraction, const float threshold, const ImVec4& color)
	{
		constexpr float height = 5.f;
		dl->AddRectFilled({ left, y }, { right, y + height }, white(0.08f), 2.f);
		if (fraction > 0.f)
			dl->AddRectFilled({ left, y }, { left + (right - left) * fraction, y + height }, col32(color), 2.f);
		if (threshold > 0.f && threshold < 1.f)
		{
			const float x = left + (right - left) * threshold;
			dl->AddLine({ x, y - 1.f }, { x, y + height + 1.f }, white(0.8f), 1.f);
		}
	}

	// One cell as a compact card: number + state badge on top, energy / nutrients / integrity as three thin bars.
	// `label` is the cell's number in this organism ("C3"); `idx` is its tracker index.
	bool draw_cell_card(const int label, const int idx, const Cell& c, const bool selected)
	{
		const ItemHit hit = place_item(idx, { k_cell_card_w, k_cell_card_h });
		ImDrawList* dl = ImGui::GetWindowDrawList();
		const CellState state = classify(c);
		const StateInfo info = state_info(state);

		dl->AddRectFilled(hit.min, hit.max, col32(k_en_col_cell_bg, (hit.hovered ? 1.f : 0.85f) * panel_opacity()), 4.f);
		dl->AddRectFilled(hit.min, { hit.min.x + 3.f, hit.max.y }, col32(info.color), 4.f, ImDrawFlags_RoundCornersLeft);
		dl->AddRect(hit.min, hit.max, selected ? white(0.9f) : col32(k_en_col_card_border), 4.f, 0, selected ? 2.f : 1.f);

		char title[16];
		std::snprintf(title, sizeof title, "C%d", label);
		dl->AddText({ hit.min.x + 9.f, hit.min.y + 2.f }, col32(k_card_label_color), title);
		const ImVec2 tag_size = ImGui::CalcTextSize(info.tag);
		dl->AddText({ hit.max.x - tag_size.x - 5.f, hit.min.y + 2.f }, col32(info.color), info.tag);

		for (int row = 0; row < 3; ++row)
		{
			const auto metric = static_cast<CellMetric>(row);
			const float fraction = metric_fraction(c, metric);
			draw_card_bar(dl, hit.min.x + 9.f, hit.max.x - 6.f, hit.min.y + 19.f + static_cast<float>(row) * 7.f,
				fraction, metric_threshold(c, metric), metric_color(metric, fraction));
		}

		if (hit.hovered)
			draw_cell_tooltip(label, c, state);
		return hit.clicked;
	}

	// One cell as a small colour block (heat-strip mode), coloured by the chosen quantity.
	bool draw_strip_block(const int label, const int idx, const Cell& c, const CellMetric metric, const bool selected)
	{
		const ItemHit hit = place_item(idx, { k_strip_block, k_strip_block });
		ImDrawList* dl = ImGui::GetWindowDrawList();

		const float fraction = metric_fraction(c, metric);
		const ImVec4 color = metric_color(metric, fraction);
		const ImVec4 fill = metric == CellMetric::Energy ? color : faded(color, 0.15f + 0.85f * fraction);

		dl->AddRectFilled(hit.min, hit.max, col32(k_en_col_cell_bg, panel_opacity()), 3.f);
		dl->AddRectFilled(hit.min, hit.max, col32(fill), 3.f);
		if (selected)
			dl->AddRect(hit.min, hit.max, white(0.95f), 3.f, 0, 2.f);
		else if (hit.hovered)
			dl->AddRect(hit.min, hit.max, white(0.5f), 3.f, 0, 1.f);

		if (hit.hovered)
			draw_cell_tooltip(label, c, classify(c));
		return hit.clicked;
	}

	// ── Toolbar and ordering ─────────────────────────────────────────────────
	bool use_strip(const int view, const int cell_count)
	{
		return view == static_cast<int>(CellView::Strip)
			|| (view == static_cast<int>(CellView::Auto) && cell_count > k_strip_auto_threshold);
	}

	// Sort and view combos, plus the metric radios while the strip is showing. Returns whether the strip is in use.
	bool draw_cells_toolbar(int& sort, int& view, int& metric, const int cell_count)
	{
		ImGui::SetNextItemWidth(k_sort_combo_w);
		ImGui::Combo("##sort", &sort, k_sort_labels, static_cast<int>(std::size(k_sort_labels)));
		ImGui::SetItemTooltip("Sort order");
		ImGui::SameLine();
		ImGui::SetNextItemWidth(k_view_combo_w);
		ImGui::Combo("##view", &view, k_view_labels, static_cast<int>(std::size(k_view_labels)));
		ImGui::SetItemTooltip("View: cards, heat-strip, or auto (strip above %d cells)", k_strip_auto_threshold);

		const bool strip = use_strip(view, cell_count);
		if (strip)
		{
			ImGui::RadioButton("E##sm", &metric, static_cast<int>(CellMetric::Energy));
			ImGui::SameLine();
			ImGui::RadioButton("N##sm", &metric, static_cast<int>(CellMetric::Nutrients));
			ImGui::SameLine();
			ImGui::RadioButton("I##sm", &metric, static_cast<int>(CellMetric::Integrity));
		}
		return strip;
	}

	// Tracker indices in display order.
	std::vector<int> sorted_cells(const OrganismTracker& tracker, const int cell_count, const CellSort sort)
	{
		std::vector<int> order(static_cast<size_t>(cell_count));
		std::iota(order.begin(), order.end(), 0);

		const auto key = [&](const int i) -> float
			{
				const Cell& c = tracker.cells[i];
				switch (sort)
				{
				case CellSort::EnergyLow:    return c.get_energy();
				case CellSort::IntegrityLow: return c.get_integrity();
				default:                     return -static_cast<float>(c.total_food_eaten_);
				}
			};
		if (sort != CellSort::Index)
			std::stable_sort(order.begin(), order.end(), [&](const int a, const int b) { return key(a) < key(b); });
		return order;
	}

	// Cards fill top-to-bottom, then left-to-right (the card area scrolls sideways).
	// The heat-strip fills left-to-right and wraps onto new rows.
	void draw_cell_grid(const OrganismTracker& tracker, const std::vector<int>& order, const std::vector<int>& cell_numbers,
		const bool strip, const CellMetric metric, int& selected_cell, bool& selected_is_spring)
	{
		const ImVec2 item = strip ? ImVec2{ k_strip_block, k_strip_block } : ImVec2{ k_cell_card_w, k_cell_card_h };
		const float  gap = strip ? k_strip_gap : k_cell_card_gap;

		ImGui::BeginChild("##cell_scroll", { -1.f, -1.f }, false, strip ? 0 : ImGuiWindowFlags_HorizontalScrollbar);

		const ImVec2 available = ImGui::GetContentRegionAvail();
		const float  room = strip ? available.x : available.y - ImGui::GetStyle().ScrollbarSize;
		const float  step = (strip ? item.x : item.y) + gap;
		const int    per_line = std::max(1, static_cast<int>((room + gap) / step));
		const ImVec2 origin = ImGui::GetCursorPos();

		for (int k = 0; k < static_cast<int>(order.size()); ++k)
		{
			const int line = k / per_line, slot = k % per_line;
			const float column = static_cast<float>(strip ? slot : line);
			const float row = static_cast<float>(strip ? line : slot);
			ImGui::SetCursorPos({ origin.x + column * (item.x + gap), origin.y + row * (item.y + gap) });

			const int idx = order[static_cast<size_t>(k)];
			const int label = idx < static_cast<int>(cell_numbers.size()) ? cell_numbers[static_cast<size_t>(idx)] : idx;
			const bool selected = !selected_is_spring && selected_cell == idx;
			const bool clicked = strip ? draw_strip_block(label, idx, tracker.cells[idx], metric, selected)
				: draw_cell_card(label, idx, tracker.cells[idx], selected);
			if (clicked)
			{
				selected_cell = idx;
				selected_is_spring = false;
			}
		}
		ImGui::EndChild();
	}
}

// ─────────────────────────────────────────────────────────────────────────────
//  Cells: state cards (or heat-strip for large organisms), click to select
// ─────────────────────────────────────────────────────────────────────────────
void OrganismTab::draw_energy_cells(const OrganismTracker& tracker, const float width)
{
	if (begin_card("EN_cells", width))
	{
		const int cell_count = std::min<int>(tracker.cell_count, static_cast<int>(tracker.cells.size()));
		const bool strip = draw_cells_toolbar(m_cell_sort_, m_cell_view_, m_strip_metric_, cell_count);

		draw_cell_grid(tracker, sorted_cells(tracker, cell_count, static_cast<CellSort>(m_cell_sort_)), m_cell_rank_,
			strip, static_cast<CellMetric>(m_strip_metric_), m_sel_cell_idx_, m_sel_is_spring_);
	}
	ImGui::EndChild();
}