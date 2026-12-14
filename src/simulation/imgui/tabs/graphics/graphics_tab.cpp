#include "graphics_tab.h"
#include <entities/matter/matter_settings.h>
#include <imgui.h>
#include <managers/cell_manager/cell_manager_settings.h>
#include <simulation/context/sim_command.h>
#include <simulation/context/sim_snapshot.h>
#include <world/world_settings.h>

#include "../../../settings/settings.h"
#include "../../../../Utils/Graphics/microscope/post_fx.h"
#include <Utils/cell_look/cell_look.h>
#include <Utils/Graphics/microscope/imaging_fx.h>

#include "imaging_ui.h"
#include "lens_ui.h"
#include "backdrop_ui.h"

namespace
{
	constexpr auto kSection = CommandSection::CellManagerEvent;
	constexpr auto kSimSection = CommandSection::SimulationEvent;
	constexpr auto kWorldSection = CommandSection::WorldEvent;

	sf::Color to_sf_color(const float(&c)[3])
	{
		return sf::Color(
			static_cast<uint8_t>(c[0] * 255.f),
			static_cast<uint8_t>(c[1] * 255.f),
			static_cast<uint8_t>(c[2] * 255.f));
	}
}

void GraphicsTab::draw(const SimSnapshot& snap, UiContext& ctx)
{
	const float cw = tab_column_width(4);
	const float ch = -1.f;

	draw_cell_ui_look(snap, ctx, cw, ch);     
	ImGui::SameLine();
	draw_background_pannel(snap, ctx, cw, ch);     
	ImGui::SameLine();
	draw_3(snap, ctx, cw, ch);  
	ImGui::SameLine();
	draw_4(snap, ctx, cw, ch); 
	ImGui::SameLine();
}

// ── Damage & death ────────────────────────────────────────────────────────────
void GraphicsTab::draw_cell_ui_look(const SimSnapshot& snap, UiContext& ctx, const float w, const float h)
{
	TabPanel panel("Cell Look", w, h);

	using S = CellLookSettings;
	ImGui::SliderFloat("Absorption", &S::absorb, 0.f, 0.8f);
	ImGui::SetItemTooltip("How much light a cell removes from what is behind it, tinted by the cell's colour.");
	ImGui::SliderFloat("Body glow", &S::body_glow, 0.f, 3.f);
	ImGui::SetItemTooltip("Faint scattered light from the inside of the cell, and its soft halo.");
	ImGui::SliderFloat("Membrane glow", &S::rim_glow, 0.f, 2.f);
	ImGui::SetItemTooltip("The bright ring at the cell edge, where scattering is strongest.");
	ImGui::SliderFloat("Membrane whiten", &S::rim_whiten, 0.f, 1.f);
	ImGui::Checkbox("Membrane uses outer colour", &S::rim_uses_outer);
	ImGui::SetItemTooltip("Off: a lightened version of the inner colour. On: the cell's outer colour (needs to be bright to show).");

	ImGui::Checkbox("Glowing tendons", &S::soft_tendons);
	ImGui::BeginDisabled(!S::soft_tendons);
	ImGui::SliderFloat("Tendon glow", &S::tendon_glow, 0.f, 2.f);
	ImGui::EndDisabled();

	draw_backdrop_ui();
}

// ── Energy & population ───────────────────────────────────────────────────────
void GraphicsTab::draw_background_pannel(const SimSnapshot& snap, UiContext& ctx, const float w, const float h)
{
	TabPanel panel("Background", w, h);
	
	using S = PostFxSettings;
	ImGui::SeparatorText("Microscope");

	ImGui::Checkbox("Focus (depth of field)", &S::focus_enabled);
	ImGui::BeginDisabled(!S::focus_enabled);
	ImGui::SliderFloat("Blur strength", &S::focus_strength, 0.f, 2.f);
	ImGui::SliderFloat("Sharp radius", &S::focus_radius, 0.f, 0.9f);
	ImGui::SliderFloat("Max blur (px)", &S::focus_max_blur_px, 0.f, 20.f);
	ImGui::Checkbox("Tie to zoom", &S::focus_tie_zoom);
	ImGui::EndDisabled();

	ImGui::Checkbox("Vignette", &S::vignette_enabled);
	ImGui::BeginDisabled(!S::vignette_enabled);
	ImGui::SliderFloat("Vignette strength", &S::vignette_strength, 0.f, 1.f);
	ImGui::SliderFloat("Vignette radius", &S::vignette_radius, 0.f, 1.f);
	ImGui::SliderFloat("Vignette softness", &S::vignette_softness, 0.05f, 1.f);
	ImGui::EndDisabled();
}

// ── Cognition ─────────────────────────────────────────────────────────────────
void GraphicsTab::draw_3([[maybe_unused]] const SimSnapshot& snap, [[maybe_unused]] UiContext& ctx,
	const float w, const float h)
{
	TabPanel panel("camera effects", w, h);

	draw_lens_ui();
}

void GraphicsTab::draw_4(const SimSnapshot& snap, UiContext& ctx, const float w, const float h)
{
	TabPanel panel("background color", w, h);

	const auto& presets = SimulationSettings::bg_presets;
	static int selected_preset = SimulationSettings::bg_preset_index;
	static float top_col[3] = {
		SimulationSettings::bg_colors[0].r / 255.f,
		SimulationSettings::bg_colors[0].g / 255.f,
		SimulationSettings::bg_colors[0].b / 255.f };
	static float bot_col[3] = {
		SimulationSettings::bg_colors[1].r / 255.f,
		SimulationSettings::bg_colors[1].g / 255.f,
		SimulationSettings::bg_colors[1].b / 255.f };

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
		ImGui::Spacing();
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

	draw_imaging_ui();
}
