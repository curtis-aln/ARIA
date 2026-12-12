// Energy tab: Feed card (what to inject, how much, and a preview of the totals afterwards).
#include "../organism_tab.h"
#include <cmath>
#include <cstdio>
#include <iterator>

using namespace org_ui;

namespace
{
	constexpr float k_feed_amount_min = 1.f;
	constexpr float k_feed_amount_max = 500.f;
	constexpr float k_preview_bar_h = 10.f;
	constexpr float k_feed_presets[] = { 10.f, 50.f, 100.f, 500.f };
	const char* const k_feed_mode_labels[] = { "Energy", "Nutrients" };

	// ── Inject preview ───────────────────────────────────────────────────────
	// What the organism's energy or nutrient total would be after pressing Inject.
	struct InjectPreview
	{
		float  current;            // organism total right now
		float  after;              // organism total after the injection
		float  capacity;           // organism capacity for this resource
		bool   exceeds_capacity;
		ImVec4 mode_color;         // colour of the selected resource
	};

	InjectPreview compute_inject_preview(const FeedMode mode, const float amount,
		const EnergyStats& stats, const OrganismTracker& tracker)
	{
		const bool energy = mode == FeedMode::Energy;

		InjectPreview preview{};
		preview.current = energy ? tracker.total_energy : tracker.total_nutrients;
		preview.capacity = energy ? tracker.max_energy : tracker.max_nutrients;

		// The injected amount is either given to each cell or split across the whole organism
		const float total_added = k_inject_is_per_cell ? amount * static_cast<float>(stats.cell_count) : amount;
		preview.after = preview.current + total_added;
		preview.exceeds_capacity = preview.after > preview.capacity;
		preview.mode_color = energy ? k_en_col_energy_line : k_en_col_nutrients;
		return preview;
	}

	// Thin bar: solid up to the current level, faded up to the level after injecting (amber if that overflows).
	void draw_preview_bar(const InjectPreview& preview)
	{
		ImDrawList* draw_list = ImGui::GetWindowDrawList();
		const ImVec2 origin = ImGui::GetCursorScreenPos();
		const float  bar_w = ImGui::GetContentRegionAvail().x;
		const auto   bar_end = [&](const float fill) { return ImVec2{ origin.x + bar_w * fill, origin.y + k_preview_bar_h }; };

		const ImVec4 after_color = preview.exceeds_capacity ? k_en_col_warn : preview.mode_color;

		draw_list->AddRectFilled(origin, bar_end(1.f), col32({ 1.f, 1.f, 1.f, 0.08f }), 3.f);                                      // track
		draw_list->AddRectFilled(origin, bar_end(safe_frac(preview.after, preview.capacity)), col32(after_color, 0.45f), 3.f);     // after inject
		draw_list->AddRectFilled(origin, bar_end(safe_frac(preview.current, preview.capacity)), col32(preview.mode_color), 3.f);  // now
		ImGui::Dummy({ bar_w, k_preview_bar_h });
	}

	// Presets in two columns; a click sets the amount.
	void draw_preset_grid(float& amount, const float column_width)
	{
		const int preset_count = static_cast<int>(std::size(k_feed_presets));
		for (int i = 0; i < preset_count; ++i)
		{
			if (i % 2 != 0)
				ImGui::SameLine();
			char label[16];
			std::snprintf(label, sizeof label, "%.0f##pre%d", k_feed_presets[i], i);
			if (ImGui::Button(label, { column_width, 0.f }))
				amount = k_feed_presets[i];
		}
	}

	// Green full-width button; hover and press brighten it.
	bool draw_inject_button()
	{
		ImGui::PushStyleColor(ImGuiCol_Button, ImVec4{ 0.18f, 0.45f, 0.22f, 1.f });
		ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4{ 0.25f, 0.58f, 0.30f, 1.f });
		ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4{ 0.32f, 0.70f, 0.38f, 1.f });
		const bool pressed = ImGui::Button("Inject##en_inject", { -1.f, 0.f });
		ImGui::PopStyleColor(3);
		return pressed;
	}
}

// ─────────────────────────────────────────────────────────────────────────────
//  Feed card: mode toggle, amount + presets, "after inject" preview
// ─────────────────────────────────────────────────────────────────────────────
void OrganismTab::draw_energy_feed(ImGuiContext& ctx, const EnergyStats& stats, const OrganismTracker& tracker)
{
	if (begin_card("EN_feed", k_en_feed_w))
	{
		ImGui::TextDisabled("Feed");
		ImGui::Separator();
		ImGui::Spacing();

		int mode = static_cast<int>(m_feed_mode_);
		if (segmented_control("##feed_mode", k_feed_mode_labels, 2, mode))
			m_feed_mode_ = static_cast<FeedMode>(mode);

		ImGui::Spacing();
		ImGui::SetNextItemWidth(-1.f);
		ImGui::SliderFloat("##feed_amount", &m_feed_amount_, k_feed_amount_min, k_feed_amount_max, "Amount = %.0f",
			ImGuiSliderFlags_Logarithmic | ImGuiSliderFlags_AlwaysClamp);

		const float column_width = std::floor((ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x) * 0.5f);
		draw_preset_grid(m_feed_amount_, column_width);

		const InjectPreview preview = compute_inject_preview(m_feed_mode_, m_feed_amount_, stats, tracker);
		ImGui::Spacing();
		ImGui::TextDisabled("After inject");
		draw_preview_bar(preview);
		ImGui::TextColored(preview.exceeds_capacity ? k_en_col_warn : k_en_col_dim,
			"%.0f -> %.0f / %.0f", preview.current, preview.after, preview.capacity);
		if (preview.exceeds_capacity)
			ImGui::SetItemTooltip("Exceeds the organism maximum");

		ImGui::Spacing();
		if (draw_inject_button())
		{
			SimCommand command{ .section = CommandSection::CellManagerEvent, .type = CommandType::InjectProtozoa };
			command.float_val = m_feed_amount_;
			command.bool_val = m_feed_mode_ == FeedMode::Energy;
			ctx.push(command);
		}
	}
	ImGui::EndChild();
}