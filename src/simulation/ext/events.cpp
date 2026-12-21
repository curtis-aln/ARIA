#include "../context/sim_command.h"
#include "../settings/settings.h"
#include "../simulation.h"
#include <imgui.h>
#include <imgui-SFML.h>
#include <SFML/System/Vector2.hpp>
#include <SFML/Window/Event.hpp>
#include <SFML/Window/Keyboard.hpp>
#include <SFML/Window/Mouse.hpp>

// ---- Mouse helpers ------------------------------------------------
void Simulation::handle_left_click(const sf::Vector2f& world_pos)
{
	SimCommand cmd{ .section = CommandSection::WorldEvent, .type = CommandType::DeselectCell };
	if (camera_.get_current_zoom() > min_zoom_to_select_protozoa)
	{
		cmd.type = CommandType::SelectAtPoint;
		cmd.position = world_pos;
	}
	push_command(cmd);
	camera_.begin_pan();
}

void Simulation::handle_left_release()
{
	camera_.end_pan();
}


// ---- Keyboard helpers ---------------------------------------------
void Simulation::handle_keyboard_events(const sf::Keyboard::Key& key)
{
	if (ImGui::GetIO().WantCaptureKeyboard)
		return;

	switch (key)
	{
	case sf::Keyboard::Key::Escape: quit(); break;
	case sf::Keyboard::Key::Space:  push_command({ .section = CommandSection::WorldEvent, .type = CommandType::TogglePause }); break;
	case sf::Keyboard::Key::O:      push_command({ .section = CommandSection::WorldEvent, .type = CommandType::StepOnce }); break;
	case sf::Keyboard::Key::R:      toggles_.m_rendering_ = !toggles_.m_rendering_; break;
	case sf::Keyboard::Key::Q:      toggles_.hide_panels = !toggles_.hide_panels; break;
	case sf::Keyboard::Key::F11:    toggle_fullscreen(); break;
	case sf::Keyboard::Key::F9:     toggle_titlebar(); break;

	case sf::Keyboard::Key::M:
		ImagingSettings::mode = static_cast<ImagingMode>((static_cast<int>(ImagingSettings::mode) + 1) % 5);
		break;

	case sf::Keyboard::Key::Home:   camera_.reset_rotation(); break;

	default:
		push_command({ .section = CommandSection::WorldEvent, .type = CommandType::KeyShortcut,
					   .int_val = static_cast<int>(key) });
		break;
	}
}

void Simulation::quit()
{
	static constexpr int k_max_iterations_before_warning = 40'000;
	const int iterations = m_sim_buffer_.begin_read().world_stats.iterations_;

	if (iterations > k_max_iterations_before_warning)
	{
		m_control_panel_.warnings.show("Quit simulation", "Every organism will be deleted.\nThis can't be undone.",
			[&] { running = false; },
			{},                                   // optional on-cancel
			WarningPopup::Severity::Danger);
	}
	else
	{
		running = false;
	}
}

// ---- Event dispatch -----------------------------------------------

void Simulation::dispatch_event(const sf::Event& event)
{
	if (event.is<sf::Event::Closed>())
		running = false;

	else if (const auto* key = event.getIf<sf::Event::KeyPressed>())
		handle_keyboard_events(key->code);
	
	else if (const auto* scroll = event.getIf<sf::Event::MouseWheelScrolled>())
	{
		if (!ImGui::GetIO().WantCaptureMouse)  // don't zoom sim if imgui is using scroll
		{
			const bool shift = sf::Keyboard::isKeyPressed(sf::Keyboard::Key::LShift)
				|| sf::Keyboard::isKeyPressed(sf::Keyboard::Key::RShift);
			if (shift)
				camera_.rotate(scroll->delta);
			else
				camera_.zoom(scroll->delta);
		}
	}

	else if (const auto* mouse = event.getIf<sf::Event::MouseButtonPressed>())
	{
		if (!ImGui::GetIO().WantCaptureMouse)
		{
			if (mouse->button == sf::Mouse::Button::Left)
				handle_left_click(camera_.window_pos_to_world_pos(mouse->position));
		}
	}
	else if (const auto* mouse = event.getIf<sf::Event::MouseButtonReleased>())
	{
		if (mouse->button == sf::Mouse::Button::Left)
			handle_left_release();
	}

}

// ---- Top-level ----------------------------------------------------
void Simulation::handle_events()
{
	ARIA_ASSERT_ROLE(Render);
	while (const std::optional event = m_window_.pollEvent())
	{
		ImGui::SFML::ProcessEvent(m_window_, *event);
		dispatch_event(*event);
	}
	camera_.update();
}

void Simulation::handle_simulation_event(SimCommand& cmd)
{
	switch (cmd.type)
	{
	case CommandType::SetUpdatingFrameRate:
		sim_state_.max_frame_rate_updating = cmd.float_val;
		updating_clock_.set_target_fps(cmd.float_val);
		break;
	case CommandType::SetMouseMode:
		m_world_.get_statistics().mouse_mode = cmd.int_val;
		break;
	default: break;
	}
}

void Simulation::handle_render_command(const SimCommand& cmd)
{
	switch (cmd.type)
	{
	case CommandType::SetRenderingFrameRate:
		render_state_.max_frame_rate_rendering = cmd.float_val;
		rendering_clock_.set_target_fps(cmd.float_val);
		break;
	case CommandType::SetZoomLevel:
		camera_.set_zoom(cmd.float_val,
			camera_.window_pos_to_world_pos(sf::Vector2f(m_window_.getSize()) * 0.5f));
		break;
	case CommandType::SetBackgroundPreset:
		SimulationSettings::bg_preset_index = cmd.int_val;
		SimulationSettings::window_color = SimulationSettings::bg_presets[cmd.int_val].colors[0];
		break;
	case CommandType::SetCustomBackground:
		SimulationSettings::bg_preset_index = static_cast<int>(SimulationSettings::bg_presets.size()) - 1;
		SimulationSettings::window_color = cmd.color_val_a;
		break;

	case CommandType::SetToSimulationTab: m_control_panel_.select_tab(TabId::Simulation); break;
	case CommandType::SetToGraphsTab:     m_control_panel_.select_tab(TabId::Graphs); break;
	case CommandType::SetToOrganismTab:   m_control_panel_.select_tab(TabId::Organism); break;
	case CommandType::SetToTaggedTab:     m_control_panel_.select_tab(TabId::Debug); break;
	case CommandType::SetToGridTab:       m_control_panel_.select_tab(TabId::Grid); break;
	case CommandType::SetToOVecDebugTab:  m_control_panel_.select_tab(TabId::OVecDebug); break;

	default: break;   // Graphs/Tagged/Grid/OVecDebug tabs: need control_panel.h for the names
	}
}