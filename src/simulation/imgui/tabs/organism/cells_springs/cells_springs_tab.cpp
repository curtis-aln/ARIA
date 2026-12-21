// Organism tab: "Cells & Springs" sub-tab. A list of the organism's cells and springs on the left, the detail view
// (cell_details.cpp / spring_details.cpp) for whichever is selected on the right.
#include "../organism_tab.h"
#include <managers/cell_manager/organism_tracker/organism_tracker.h>
#include <Utils/Graphics/organism_overlay/organism_overlay.h>

using namespace org_ui;

namespace
{
	constexpr float k_list_w = 132.f;
	constexpr float k_row_h = 22.f;
	constexpr float k_swatch = 12.f;
	constexpr float k_swatch_mute = 0.70f;   // 1 = original colour, 0 = fully blended into the row background

	constexpr ImVec4 k_row_bg = { 0.15f, 0.16f, 0.19f, 1.f };
	constexpr ImVec4 k_row_bg_hover = { 0.20f, 0.21f, 0.26f, 1.f };
	constexpr ImVec4 k_row_bg_selected = { 0.24f, 0.26f, 0.32f, 1.f };

	// Pulls a genome colour toward the dark row background so the chip isn't loud.
	ImU32 muted_u32(const sf::Color& c)
	{
		const auto mix = [](const float channel, const float background) { return (channel / 255.f) * k_swatch_mute + background * (1.f - k_swatch_mute); };
		return col32({ mix(c.r, k_row_bg.x), mix(c.g, k_row_bg.y), mix(c.b, k_row_bg.z), 1.f });
	}

	// Full-width clickable row: dark neutral background, small split colour chip on the left.
	// `upper` fills the chip's top-left triangle, `lower` the bottom-right (same colour twice = flat).
	bool colour_row(const char* id, const char* text, const sf::Color& upper, const sf::Color& lower, const bool selected)
	{
		const float width = ImGui::GetContentRegionAvail().x;
		const ImVec2 p0 = ImGui::GetCursorScreenPos();
		const ImVec2 p1 = { p0.x + width, p0.y + k_row_h };

		const bool pressed = ImGui::InvisibleButton(id, { width, k_row_h });
		const bool hovered = ImGui::IsItemHovered();
		ImDrawList* dl = ImGui::GetWindowDrawList();

		// Idle rows fade with the panel's opacity; hovered and selected ones stay solid so they remain readable
		const ImVec4& background = selected ? k_row_bg_selected : hovered ? k_row_bg_hover : k_row_bg;
		dl->AddRectFilled(p0, p1, col32(background, selected || hovered ? 1.f : panel_opacity()), 3.f);
		if (selected)
			dl->AddRect(p0, p1, IM_COL32(255, 255, 255, 90), 3.f, 0, 1.f);

		const float chip_left = p0.x + 6.f, chip_right = chip_left + k_swatch;
		const float chip_top = p0.y + (k_row_h - k_swatch) * 0.5f, chip_bottom = chip_top + k_swatch;
		dl->AddTriangleFilled({ chip_left, chip_top }, { chip_right, chip_top }, { chip_left, chip_bottom }, muted_u32(upper));
		dl->AddTriangleFilled({ chip_right, chip_top }, { chip_right, chip_bottom }, { chip_left, chip_bottom }, muted_u32(lower));
		dl->AddRect({ chip_left, chip_top }, { chip_right, chip_bottom }, IM_COL32(0, 0, 0, 120), 0.f, 0, 1.f);

		const ImVec2 text_pos = { chip_right + 8.f, p0.y + (k_row_h - ImGui::GetTextLineHeight()) * 0.5f };
		dl->AddText(text_pos, selected ? IM_COL32(217, 222, 235, 255) : IM_COL32(178, 184, 199, 255), text);
		return pressed;
	}
}

void OrganismTab::draw_cells_springs_tab(UiContext& ctx, const ProtozoaTracker& organism)
{
	const int cell_count = organism.cell_count;
	const int spring_count = static_cast<int>(organism.tendon_count);

	if (cell_count == 0 && spring_count == 0)
	{
		ImGui::TextDisabled("No cells or springs.");
		return;
	}

	// Keep the selection on something that exists
	if (spring_count == 0)    m_sel_is_spring_ = false;
	else if (cell_count == 0) m_sel_is_spring_ = true;

	draw_entity_list(organism);
	ImGui::SameLine();

	if (!m_sel_is_spring_)
		draw_cell_detail(ctx, organism.cells[m_sel_cell_idx_], organism.bodies[m_sel_cell_idx_]);
	else
		draw_spring_detail(ctx, organism.springs[m_sel_spring_idx_], m_spring_rank_[m_sel_spring_idx_]);
}

// Cells first (outer colour top-left, inner bottom-right), then springs named by the two cells they join.
void OrganismTab::draw_entity_list(const ProtozoaTracker& organism)
{
	ImGui::BeginChild("CS_list", { k_list_w, -1.f }, true);
	ImGui::Checkbox("Follow cell", &OrganismOverlaySettings::follow_cell);

	for (int k = 0; k < organism.cell_count; ++k)
	{
		const int i = m_cell_order_[k];
		const Cell& cell = organism.cells[i];

		char id[16], label[24];
		std::snprintf(id, sizeof id, "##cell%d", k);
		std::snprintf(label, sizeof label, "Cell %d", k);
		if (colour_row(id, label, cell.outer_color(), cell.inner_color(), !m_sel_is_spring_ && m_sel_cell_idx_ == i))
		{
			m_sel_cell_idx_ = i;
			m_sel_is_spring_ = false;
			OrganismOverlaySettings::follow_cell = true;   // picking a cell moves the camera to it
		}
	}

	if (organism.tendon_count > 0)
	{
		ImGui::Separator();
		ImGui::TextDisabled("Springs");
	}
	for (int k = 0; k < static_cast<int>(organism.tendon_count); ++k)
	{
		const int i = m_spring_order_[k];
		const Tendon& spring = organism.springs[i];
		const IndexLabel from(relative_cell_index(spring.cell_A_id)), to(relative_cell_index(spring.cell_B_id));

		char id[16], label[40];
		std::snprintf(id, sizeof id, "##spr%d", k);
		std::snprintf(label, sizeof label, "Spring %d: %s-%s", k, from.text, to.text);

		const sf::Color color = spring.genome.outer_color();
		if (colour_row(id, label, color, color, m_sel_is_spring_ && m_sel_spring_idx_ == i))
		{
			m_sel_spring_idx_ = i;
			m_sel_is_spring_ = true;
		}
	}

	ImGui::EndChild();
}