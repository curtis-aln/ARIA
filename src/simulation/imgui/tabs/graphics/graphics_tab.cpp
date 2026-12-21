#include "graphics_tab.h"

#include <cstdint>
#include <imgui.h>
#include <simulation/context/sim_command.h>
#include <Utils/Graphics/cell_look/cell_look.h>
#include <Utils/Graphics/microscope/ui/microscope_ui.h>

#include "../../../settings/settings.h"
#include <Utils/Graphics/soft_body/soft_body_ui.h>
#include <Utils/Graphics/camera/plate_view.h>


namespace
{
	void species_look_ui(const char* name, SpeciesLook& s)
	{
		if (!ImGui::TreeNode(name))
			return;
		ImGui::SliderFloat("Absorb x", &s.absorb, 0.f, 4.f);
		ImGui::SliderFloat("Body glow x", &s.body_glow, 0.f, 2.f);
		ImGui::SliderFloat("Rim glow x", &s.rim_glow, 0.f, 4.f);
		ImGui::SliderFloat("Rim whiten x", &s.rim_whiten, 0.f, 4.f);
		ImGui::TreePop();
	}
}

namespace
{
	constexpr auto kSimSection = CommandSection::SimulationEvent;

	sf::Color to_sf_color(const float(&c)[3])
	{
		return sf::Color(
			static_cast<std::uint8_t>(c[0] * 255.f),
			static_cast<std::uint8_t>(c[1] * 255.f),
			static_cast<std::uint8_t>(c[2] * 255.f));
	}
}

void GraphicsTab::draw([[maybe_unused]] const SimSnapshot& snap, UiContext& ctx)
{
	if (!ImGui::BeginTabBar("##graphics_subtabs"))
		return;

	if (ImGui::BeginTabItem("Scene"))
	{
		draw_scene_subtab(ctx);
		ImGui::EndTabItem();
	}
	if (ImGui::BeginTabItem("Optics"))
	{
		draw_optics_subtab();
		ImGui::EndTabItem();
	}
	ImGui::EndTabBar();
}

// ── Soft bodies ───────────────────────────────────────────────────────────────
void GraphicsTab::draw_soft_body_panel(const float w, const float h)
{
	TabPanel panel("Soft Bodies", w, h);

	draw_soft_body_ui();
}

void GraphicsTab::draw_scene_subtab(UiContext& ctx)
{
	const float cw = tab_column_width(3);
	const float ch = -1.f;

	draw_cell_look_panel(cw, ch);        ImGui::SameLine();
	draw_soft_body_panel(cw, ch);        ImGui::SameLine();
	draw_background_panel(ctx, cw, ch);

}

void GraphicsTab::draw_optics_subtab()
{
	const float cw = tab_column_width(2);
	const float ch = -1.f;

	draw_microscope_panel(cw, ch);       ImGui::SameLine();
	draw_lens_panel(cw, ch);
}

// ── Cell look ─────────────────────────────────────────────────────────────────
void GraphicsTab::draw_cell_look_panel(const float w, const float h)
{
	TabPanel panel("Cell Look", w, h);
	using S = CellLookSettings;

	ImGui::SeparatorText("Per kind");
	species_look_ui("Cells", S::cells);
	species_look_ui("Matter", S::matter);
	species_look_ui("Food", S::food);

	ImGui::SeparatorText("Body");
	ImGui::SliderFloat("Absorption", &S::absorb, 0.f, 0.8f);
	tip("How much light a cell removes from what is behind it, tinted by the cell's colour.");
	ImGui::SliderFloat("Body glow", &S::body_glow, 0.f, 3.f);
	tip("Faint scattered light from the inside of the cell, and its soft halo.");

	ImGui::SeparatorText("Membrane");
	ImGui::SliderFloat("Membrane glow", &S::rim_glow, 0.f, 2.f);
	tip("The bright ring at the cell edge, where scattering is strongest.");
	ImGui::SliderFloat("Membrane whiten", &S::rim_whiten, 0.f, 1.f);
	tip("How far the membrane colour is pushed toward white.");
	ImGui::Checkbox("Membrane uses outer colour", &S::rim_uses_outer);
	tip("Off: a lightened version of the inner colour. On: the cell's outer colour (needs to be bright to show).");

	ImGui::SeparatorText("Tendons");
	ImGui::Checkbox("Glowing tendons", &S::soft_tendons);
	tip("Draw tendons with a soft glow.");
	ImGui::BeginDisabled(!S::soft_tendons);
	ImGui::SliderFloat("Tendon glow", &S::tendon_glow, 0.f, 2.f);

	ImGui::SliderFloat("Tendon end fade", &CellLookSettings::tendon_end_fade, 0.f, 1.f);

	ImGui::EndDisabled();


}

// ── Background ────────────────────────────────────────────────────────────────
void GraphicsTab::draw_background_panel(UiContext& ctx, const float w, const float h)
{
	TabPanel panel("Background", w, h);

	const auto& presets = SimulationSettings::bg_presets;

	// Editor state, seeded once from the live settings.
	static int   selected_preset = SimulationSettings::bg_preset_index;
	static float top_col[3] = {
		SimulationSettings::bg_colors[0].r / 255.f,
		SimulationSettings::bg_colors[0].g / 255.f,
		SimulationSettings::bg_colors[0].b / 255.f };
	static float bot_col[3] = {
		SimulationSettings::bg_colors[1].r / 255.f,
		SimulationSettings::bg_colors[1].g / 255.f,
		SimulationSettings::bg_colors[1].b / 255.f };

	ImGui::SeparatorText("Colour");
	const bool open = ImGui::BeginCombo("##bg_preset", presets[selected_preset].name.c_str());
	tip("Colour scheme for the world background. Pick Custom to choose your own colours.");
	if (open)
	{
		for (int i = 0; i < static_cast<int>(presets.size()); ++i)
		{
			const bool is_selected = (selected_preset == i);
			if (ImGui::Selectable(presets[i].name.c_str(), is_selected))
			{
				selected_preset = i;
				if (presets[i].name != "Custom")
					ctx.push({ .section = kSimSection, .type = CommandType::SetBackgroundPreset, .int_val = i });
			}
			if (is_selected)
				ImGui::SetItemDefaultFocus();
		}
		ImGui::EndCombo();
	}

	if (presets[selected_preset].name == "Custom")
	{
		ScopedIndent indent;
		bool changed = false;
		changed |= ImGui::ColorEdit3("Top", top_col);
		tip("Colour at the top of the background gradient.");
		changed |= ImGui::ColorEdit3("Bottom", bot_col);
		tip("Colour at the bottom of the background gradient.");

		if (changed)
		{
			SimCommand cmd{ .section = kSimSection, .type = CommandType::SetCustomBackground };
			cmd.color_val_a = to_sf_color(top_col);
			cmd.color_val_b = to_sf_color(bot_col);
			ctx.push(cmd);
		}
	}

	draw_backdrop_ui();
}

// ── Microscope ────────────────────────────────────────────────────────────────
void GraphicsTab::draw_microscope_panel(const float w, const float h)
{
	TabPanel panel("Microscope", w, h);

	draw_post_fx_ui();
	draw_imaging_ui();   // last: its height changes with the contrast method

	draw_plate_ui();
}

// ── Lens ──────────────────────────────────────────────────────────────────────
void GraphicsTab::draw_lens_panel(const float w, const float h)
{
	TabPanel panel("Lens", w, h);

	draw_lens_ui();
}