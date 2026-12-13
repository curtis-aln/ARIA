#include "../graphs/plot_utils.h"

#include "simulation_tab.h"
#include <cstdint>
#include <cstdio>
#include <imgui.h>
#include <SFML/Graphics/Color.hpp>

#include <simulation/context/sim_command.h>
#include <simulation/context/sim_snapshot.h>
#include "../../../../Utils/Graphics/microscope/post_fx.h" 
#include "../../../../Utils/Graphics/backdrop/depth_backdrop.h"
#include <world/world_settings.h>
#include <simulation/settings/settings.h>

namespace
{
	constexpr auto kSimSection = CommandSection::SimulationEvent;
	constexpr auto kWorldSection = CommandSection::WorldEvent;

	// Frame-rate cap slider: the far right end of the slider means "unlimited" (sent as 0)
	void fps_cap_slider(UiContext& ctx, const char* id, const char* name, const float current_cap,
		const float slider_max, const float unlimited_above, const CommandType type, const char* tooltip)
	{
		const bool unlimited = current_cap <= 0.f;
		float v = unlimited ? slider_max : current_cap;

		char fmt[48];
		std::snprintf(fmt, sizeof fmt, unlimited ? "%s Max FPS: MAX" : "%s Max FPS %%.1f", name);

		ImGui::SetNextItemWidth(-1.f);
		if (ImGui::SliderFloat(id, &v, 30.f, slider_max, fmt))
		{
			SimCommand cmd{ .section = kSimSection, .type = type,
							.float_val = (v > unlimited_above) ? 0.f : v };
			ctx.push(cmd);
		}
		ITab::tip(tooltip);
	}

	// One of the four mouse tools. The index in kMouseTools is the mode number sent to the sim.
	struct MouseTool
	{
		const char* name;
		ImVec4      active_color;
		const char* tip;
	};

	constexpr int kMouseToolCount = 4;
	const MouseTool kMouseTools[kMouseToolCount] = {
		{ "Add",{ 0.2f,  0.5f,  0.2f,  1.f }, "Spawn the selected types inside the circle around the cursor. Click again to turn the tool off." },
		{ "Remove",{ 0.6f,  0.2f,  0.2f,  1.f }, "Delete the selected types inside the circle around the cursor. Click again to turn the tool off." },
		{ "Attract",{ 0.2f,  0.35f, 0.6f,  1.f }, "Pull the selected types toward the cursor. Click again to turn the tool off." },
		{ "Repel",{ 0.55f, 0.35f, 0.15f, 1.f }, "Push the selected types away from the cursor. Click again to turn the tool off." },
	};

	// Checkbox that sets both the "add" and "remove" flag for one target type (cells or food)
	void mouse_target_checkbox(UiContext& ctx, const char* label, bool& local,
		bool WorldToggles::* add_field, bool WorldToggles::* remove_field, const char* tooltip)
	{
		if (ImGui::Checkbox(label, &local))
		{
			ctx.world_toggles.*add_field = local;
			ctx.world_toggles.*remove_field = local;
			ITab::push_world_toggles(ctx);
		}
		ITab::tip(tooltip);
	}

	sf::Color to_sf_color(const float(&c)[3])
	{
		return sf::Color(
			static_cast<uint8_t>(c[0] * 255.f),
			static_cast<uint8_t>(c[1] * 255.f),
			static_cast<uint8_t>(c[2] * 255.f));
	}
}

void SimulationTab::draw(const SimSnapshot& snap, UiContext& ctx)
{
	// 4 panels: Playback | Mouse Tools | Toggles | UI & Camera
	const float cw = tab_column_width(4);
	const float ch = -1.f;

	draw_playback_panel(snap, ctx, cw, ch);  ImGui::SameLine();
	draw_mouse_panel(snap, ctx, cw, ch);     ImGui::SameLine();
	draw_toggles(snap, ctx, cw, ch);         ImGui::SameLine();
	draw_view_panel(snap, ctx, -1.f, ch);
}

// ── Playback ──────────────────────────────────────────────────────────────────
void SimulationTab::draw_playback_panel(const SimSnapshot& snap, UiContext& ctx, const float w, const float h)
{
	TabPanel panel("Playback", w, h);

	if (ImGui::BeginTable("##play_stats", 2, ImGuiTableFlags_SizingFixedFit))
	{
		ImGui::TableNextColumn(); ImGui::Text("Time:  %s", PlotUtils::format_time(snap.sim_stats.total_time_elapsed).c_str());
		ImGui::TableNextColumn(); ImGui::Text("Render FPS %.1f", snap.sim_stats.rendering_frame_rate);

		ImGui::TableNextColumn(); ImGui::Text("Frame: %u", snap.world_stats.iterations_);
		ImGui::TableNextColumn(); ImGui::Text("Update FPS %.1f", snap.sim_stats.updating_frame_rate);

		ImGui::TableNextColumn(); ImGui::Text("Iter/s: %.1f", snap.world_stats.iterations_per_second);
		ImGui::EndTable();
	}

	const float sp = ImGui::GetStyle().ItemSpacing.x;
	const float bw = (ImGui::GetContentRegionAvail().x - sp) * 0.5f;

	if (ImGui::Button(snap.world_toggles.paused ? "Resume [Spc]" : "Pause  [Spc]", { bw, 0.f }))
	{
		ctx.world_toggles.paused = !snap.world_toggles.paused;   // change first, then push
		push_world_toggles(ctx);
	}
	tip("Freeze or resume the simulation. The UI and camera keep running while paused.");

	ImGui::SameLine();
	if (ImGui::Button("Step [O]", { -1.f, 0.f }))
	{
		ctx.world_toggles.m_tick_frame_time = true;
		ctx.world_toggles.paused = true;   // stepping implies pausing
		push_world_toggles(ctx);
	}
	tip("Advance the simulation by one update, then stay paused.");

	ImGui::Spacing();
	fps_cap_slider(ctx, "##updating fps", "Updating", snap.sim_stats.max_frame_rate_updating,
		410.f, 400.f, CommandType::SetUpdatingFrameRate,
		"Upper limit on simulation updates per second. Drag fully right for no limit.");

	ImGui::Spacing();
	fps_cap_slider(ctx, "##rendering fps", "Rendering", snap.sim_stats.max_frame_rate_rendering,
		150.f, 140.f, CommandType::SetRenderingFrameRate,
		"Upper limit on drawn frames per second. Drag fully right for no limit.");

	ImGui::Spacing();
	cmd_slider_int(ctx, kWorldSection, "", WorldSettings::tick_sim_multiplier, 1, 30, "update sub-iterations %d",
		CommandType::SetSubIterations,
		"How many simulation sub-iterations run for each update. Higher values mean more work per update.");

	ImGui::Spacing();
	if (ImGui::Button("Reset Simulation", { -1.f, 0.f }))
	{
		warnings.show("Reset world", "Every organism will be deleted.\nThis can't be undone.",
			[&] { ctx.push({ .section = kWorldSection, .type = CommandType::ResetSimulation }); },
			{},                                   // optional on-cancel
			WarningPopup::Severity::Danger);
	}
	tip("Throw away the current world and start a fresh simulation.");

	warnings.draw();
}

// ── Mouse tools ───────────────────────────────────────────────────────────────
void SimulationTab::draw_mouse_panel(const SimSnapshot& snap, UiContext& ctx, const float w, const float h)
{
	TabPanel panel("Mouse Tools", w, h);

	draw_mouse_mode_buttons(ctx);

	ImGui::Spacing();
	if (m_mouse_mode_ != -1)
		draw_mouse_options(snap, ctx);
	else
		ImGui::TextDisabled("Pick a tool to see its options.");
}

void SimulationTab::draw_mouse_mode_buttons(UiContext& ctx)
{
	const float sp = ImGui::GetStyle().ItemSpacing.x;
	const float hw = (ImGui::GetContentRegionAvail().x - sp) * 0.5f;

	// Two buttons per row
	for (int mode = 0; mode < kMouseToolCount; ++mode)
	{
		const MouseTool& tool = kMouseTools[mode];
		const bool is_active = (m_mouse_mode_ == mode);
		const bool right_column = (mode % 2 == 1);

		if (right_column) ImGui::SameLine();

		ImGui::PushID(mode);
		if (is_active) ImGui::PushStyleColor(ImGuiCol_Button, tool.active_color);
		const bool clicked = ImGui::Button(tool.name, { right_column ? -1.f : hw, 0.f });
		if (is_active) ImGui::PopStyleColor();
		ImGui::PopID();
		tip(tool.tip);

		if (clicked)
		{
			m_mouse_mode_ = is_active ? -1 : mode;   // clicking the active tool turns it off

			ctx.push({ .section = kSimSection, .type = CommandType::SetMouseMode, .int_val = m_mouse_mode_ });

			ctx.world_toggles.show_influence_radius = (m_mouse_mode_ != -1);
			push_world_toggles(ctx);
		}
	}
}

// Only called while a tool is active
void SimulationTab::draw_mouse_options(const SimSnapshot& snap, UiContext& ctx)
{
	ImGui::TextDisabled("%s:", kMouseTools[m_mouse_mode_].name);

	mouse_target_checkbox(ctx, "Cells##shared", m_cells_,
		&WorldToggles::mouse_add_cells, &WorldToggles::mouse_rem_cells, "Apply the active tool to cells.");
	ImGui::SameLine();
	mouse_target_checkbox(ctx, "Food##shared", m_food_,
		&WorldToggles::mouse_add_food, &WorldToggles::mouse_rem_food, "Apply the active tool to food.");

	ImGui::Spacing();
	ImGui::Separator();

	cmd_slider_int(ctx, kWorldSection, "", snap.world_stats.mouse_intensity, 1, 25, "Intensity %d%%",
		CommandType::SetMouseIntensity,
		"How strongly the tool acts each tick. Higher values affect more, or push harder.");

	cmd_slider_float(ctx, kWorldSection, "", snap.world_stats.mouse_radius, 200.f, 100000.f, "Radius %.0f",
		CommandType::SetInfluenceRadius,
		"Size of the circle around the cursor that the tool affects, in world units.");

	ImGui::Spacing();
	ImGui::Text("Highlighted Cells: %u", snap.world_stats.highlighted_cells);
	ImGui::Text("Highlighted Food: %u", snap.world_stats.highlighted_food);
}

void SimulationTab::draw_background_options(const SimSnapshot& snap, UiContext& ctx)
{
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
}


void SimulationTab::draw_toggles(const SimSnapshot& snap, UiContext& ctx, const float w, const float h)
{
	TabPanel panel("Toggles", w, h, nullptr, {}, false);

	ImGui::Columns(2, nullptr, false);

	// ---- Column 1: simulation + grids ----
	ImGui::SeparatorText("Simulation");
	toggle(snap, ctx, "Collisions", &WorldToggles::toggle_collisions, "C");
	tip("Turn collisions between bodies on or off.");
	toggle(snap, ctx, "Rendering", &SimulationToggles::m_rendering_, "R");
	tip("Turn world drawing on or off. The simulation keeps running, which is useful for speed.");
	toggle(snap, ctx, "Track Stats", &WorldToggles::track_statistics, "T");
	tip("Record statistics over time for the graphs. Turn it off to save a little CPU.");

	ImGui::SeparatorText("Grids");
	toggle(snap, ctx, "Cell Grid", &WorldToggles::draw_collision_grid, "G");
	tip("Draw the collision grid that cells are sorted into.");
	toggle(snap, ctx, "Food Grid", &WorldToggles::draw_food_grid, "F");
	tip("Draw the grid that food is sorted into.");
	toggle(snap, ctx, "Collision Grid", &CellManagerToggles::show_newborn_grid);
	tip("Shows the collision grid behind the objects of the simulation.");
	toggle(snap, ctx, "Background Grid", &WorldToggles::draw_background_grid);
	tip("Shows a visual-only grid in the background of the simulation.");

	ImGui::NextColumn();

	// ---- Column 2: render filters + debug ----
	ImGui::SeparatorText("Render");
	toggle(snap, ctx, "Cells", &WorldToggles::render_cells);
	tip("Draw cells.");
	toggle(snap, ctx, "Food", &WorldToggles::render_food);
	tip("Draw food.");
	toggle(snap, ctx, "Cell Matter", &WorldToggles::render_cells_matter);
	tip("Draw cell matter.");
	toggle(snap, ctx, "World Border", &WorldToggles::draw_world_border);
	tip("Draw the world border. Useful for debugging world bounds.");

	ImGui::SeparatorText("Debug");
	toggle(snap, ctx, "Debug Mode", &WorldToggles::debug_mode, "D");
	tip("Show debug overlays and extra debug information.");
	toggle(snap, ctx, "Only Newborns", &CellManagerToggles::show_only_newborns);
	tip("Only show cells that have been recently born. Useful for debugging reproduction.");

	ImGui::Columns(1);
}

// ── UI & camera ───────────────────────────────────────────────────────────────
void SimulationTab::draw_view_panel(const SimSnapshot& snap, UiContext& ctx, const float w, const float h)
{
	TabPanel panel("UI & Camera", w, h);

	ImGui::SetNextItemWidth(-1.f);
	if (ImGui::SliderFloat("##uiscale", &m_ui_scale_, 50.f, 200.f, "UI Scale %.0f%%"))
		ImGui::GetIO().FontGlobalScale = m_ui_scale_ / 100.f;
	tip("Scale the UI text, and with it the widgets. Does not change the simulation view.");

	cmd_slider_float(ctx, kSimSection, "", snap.sim_stats.camera_zoom, 0.0025f, 11.f, "Zoom %.3fx",
		CommandType::SetZoomLevel,
		"Camera zoom. The scale is logarithmic, so small zoom levels get more precision.",
		ImGuiSliderFlags_Logarithmic);

	ImGui::SetNextItemWidth(-1.f);
	ImGui::SliderFloat("##camfriction", &m_camera_friction_, 0.f, 1.f, "Camera Friction %.2f");
	tip("Damping of camera movement. Deprecated.");

	ImGui::Spacing();
	ImGui::TextDisabled("World Settings");
	ImGui::Separator();

	// Writes the setting directly as well as pushing the command (unlike cmd_slider_*), so it stays as is.
	ImGui::SetNextItemWidth(-1.f);
	if (ImGui::SliderFloat("##world_radius", &WorldSettings::bounds_radius, 1000, max_bounds_radius, "world radius %.0f"))
		ctx.push({ .section = kWorldSection, .type = CommandType::SetWorldRadius, .float_val = WorldSettings::bounds_radius });
	tip("Radius of the circular world, in world units.");

	toggle(snap, ctx, "central gravity", &WorldToggles::central_gravity);
	tip("Pull everything gently toward the centre of the world.");

	draw_background_options(snap, ctx);

	draw_backdrop_ui();
}