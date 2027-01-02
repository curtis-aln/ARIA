#include "../simulation.h"
#include "../imgui/misc/theme.h"
#include <imgui.h>
#include <imgui-SFML.h>
#include <implot.h>
#include <iostream>
#include <SFML/System/Time.hpp>
#include <simulation/context/sim_command.h>
#include <simulation/context/sim_snapshot.h>
#include <string.h>
#include <algorithm>
#include "../../Utils/Graphics/organism_overlay/organism_overlay.h"
#include <cmath>
#include <environment/env_overlay.h>

namespace
{
	// Ring round selected food or matter. Projecting each point keeps it correct when rotated or tilted.
	void draw_selection_ring(const SimSnapshot& snap, const Camera& camera)
	{
		const SelectionKind kind = selection_kind(snap);
		if (kind != SelectionKind::Food && kind != SelectionKind::Matter)
			return;

		const Body& body = kind == SelectionKind::Food ? snap.food_tracker.body : snap.matter_tracker.body;
		const float radius = body.get_radius() * 1.35f;

		constexpr int n = 40;
		ImVec2 points[n];
		for (int i = 0; i < n; ++i)
		{
			const float a = 6.2831853f * static_cast<float>(i) / n;
			const auto p = camera.world_to_pixel(body.get_pos() + sf::Vector2f{ std::cos(a), std::sin(a) } * radius);
			if (!p)
				return;   // point can't be projected: skip the ring this frame
			points[i] = { p->x, p->y };
		}
		ImGui::GetBackgroundDrawList()->AddPolyline(points, n, IM_COL32(255, 255, 255, 220), ImDrawFlags_Closed, 2.f);
	}
}


void Simulation::init_imGUI()
{
	const bool imgui_initialized = ImGui::SFML::Init(m_window_, false);   // no built-in font: FontManager builds the atlas
	if (!imgui_initialized)
		std::cerr << "[ERROR]: Failed to initialize ImGui-SFML\n";

	apply_aria_theme();

	m_control_panel_.appearance().ui_scale =
		std::clamp((ui_scale_percent > 0.f ? ui_scale_percent : 100.f) / 100.f, 0.5f, 2.f);
	m_control_panel_.init_appearance();

	m_control_panel_.set_main_window(m_window_);

	ImPlot::CreateContext();
	apply_aria_implot_theme();
	if (imgui_initialized)
		std::cout << "[startup] ImGui initialized.\n";
}


void Simulation::handle_imGUI(const SimSnapshot& snap, float dt)
{
	m_control_panel_.apply_appearance();   // atlas rebuilds happen only here, before NewFrame
	ImGui::SFML::Update(m_window_, sf::seconds(dt));

	SimulationToggles  sim_copy = toggles_;
	WorldToggles       world_copy = snap.world_toggles;
	FoodToggles        food_copy = snap.food_toggles;
	CellManagerToggles cell_copy = snap.cell_toggles;
	UiContext ctx{ sim_copy, cell_copy, world_copy, food_copy, m_cmd_mutex, m_commands, m_render_commands_,
			   m_control_panel_.appearance() };
	
	draw_selection_ring(snap, camera_);
	draw_organism_overlay(snap, camera_);
	draw_environment_overlay(snap, camera_, ctx);

	m_control_panel_.draw(snap, ctx, dt);

	push_toggle_diffs(ctx, world_copy, snap.world_toggles, CommandSection::WorldEvent, CommandType::SetWorldToggle);
	push_toggle_diffs(ctx, food_copy, snap.food_toggles, CommandSection::FoodManagerEvent, CommandType::SetFoodToggle);
	toggles_ = sim_copy;

	draw_microscope_hud(camera_.get_current_zoom(), m_window_.getSize());
	draw_imaging_label(m_imaging_style_, m_window_.getSize());

	for (const SimCommand& c : m_render_commands_)
		handle_render_command(c);
	m_render_commands_.clear();
}


void Simulation::extinction_popup() // TODO: depricated
{
	if (ImGui::BeginPopupModal("New Simulation", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
	{
		// Center the popup
		ImGui::SetWindowPos(
			ImVec2(
				(ImGui::GetIO().DisplaySize.x - ImGui::GetWindowSize().x) * 0.5f,
				(ImGui::GetIO().DisplaySize.y - ImGui::GetWindowSize().y) * 0.5f
			)
		);

		static int starting_food = 1000;
		static int starting_protozoa = 50;
		static int max_food = 2000;
		static int max_protozoa = 200;
		static float world_radius = 10'000;

		static float mutation_rate = 0.01f;
		static float mutation_range = 0.1f;
		static float food_spawn_rate = 0.5f;

		ImGui::SeparatorText("Simulation Settings");

		int step_1 = 100;
		int step_fast = 1000;
		ImGui::InputInt("Starting Food", &starting_food, step_1, step_fast);
		ImGui::InputInt("Starting Protozoa", &starting_protozoa, step_1, step_fast);
		ImGui::InputInt("Max Food", &max_food, step_1, step_fast);
		ImGui::InputInt("Max Protozoa", &max_protozoa, step_1, step_fast);

		float step_2 = 1000.f;
		float step_fast_2 = 10'000.f;
		ImGui::InputFloat("World radius", &world_radius, step_2, step_fast_2);
#
		ImGui::Spacing();

		ImGui::SeparatorText("Evolution Settings");

		ImGui::InputFloat("Mutation Rate", &mutation_rate, 0.001f, 0.01f, "%.4f");
		ImGui::InputFloat("Mutation Range", &mutation_range, 0.01f, 0.1f, "%.4f");
		ImGui::InputFloat("Food Spawn Rate", &food_spawn_rate, 0.01f, 1.0f, "%.2f");

		ImGui::Spacing();

		if (ImGui::Button("Start"))
		{

			ImGui::CloseCurrentPopup();
		}

		ImGui::SameLine();

		if (ImGui::Button("Cancel"))
		{
			ImGui::CloseCurrentPopup();
		}

		ImGui::EndPopup();
	}
}