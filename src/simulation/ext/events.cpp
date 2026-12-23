#include "../context/sim_command.h"
#include "../settings/settings.h"
#include "../simulation.h"
#include <imgui.h>
#include <imgui-SFML.h>
#include <SFML/System/Vector2.hpp>
#include <SFML/Window/Event.hpp>
#include <SFML/Window/Keyboard.hpp>
#include <SFML/Window/Mouse.hpp>

#include <environment/env_overlay.h>

#include <cmath>

#include <persistence/organism_blueprint.h>


namespace
{
	constexpr float k_trackpad_gesture_s = 0.3f;   // a burst of wheel events closer together than this is one gesture
	constexpr float k_follow_pause_s = 0.6f;

	constexpr float k_touchpad_rotate_px = 100.f;   // two finger travel, in pixels, per rotation notch
}

// ---- Mouse helpers ------------------------------------------------
void Simulation::handle_left_click(const sf::Vector2f& world_pos)
{
	if (Placement::pending)
	{
		SimCommand cmd{ .section = CommandSection::CellManagerEvent, .type = CommandType::SpawnOrganism };
		cmd.position = world_pos;
		cmd.blueprint = std::move(Placement::pending);
		push_command(std::move(cmd));
		return;
	}

	if (EnvUi::wants_mouse) return;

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

void Simulation::handle_wheel(const WheelEvent& e)
{
	const float now = render_state_.total_time_elapsed;

	// A mouse wheel sends whole notches; a trackpad sends fractional and horizontal deltas. A burst is one gesture,
	// even if one delta happens to land on a whole notch.
	if (e.precise || e.horizontal)
		m_trackpad_until_ = now + k_trackpad_gesture_s;
	const bool trackpad = now < m_trackpad_until_;

	if (trackpad && touchpad_active())
		return;   // DirectManipulation is handling this gesture

	if (e.ctrl)   // ctrl + wheel, which is also how a pinch arrives
		camera_.zoom(trackpad ? e.delta * camera_.m_pinch_zoom_gain_ : e.delta);
	else if (e.shift)
		camera_.rotate(e.delta);
	else if (trackpad)
	{
		const float px = camera_.m_trackpad_pan_px_;
		camera_.pan_pixels(e.horizontal ? sf::Vector2f{ e.delta * px, 0.f } : sf::Vector2f{ 0.f, -e.delta * px });
		m_follow_pause_ = k_follow_pause_s;
	}
	else
		camera_.zoom(e.delta);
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

	case sf::Keyboard::Key::V:      PlateSettings::enabled = !PlateSettings::enabled; break;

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
	
#ifndef _WIN32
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
#endif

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

	for (const WheelEvent& e : take_wheel_events())
		if (!ImGui::GetIO().WantCaptureMouse)
			handle_wheel(e);


	update_touchpad();   // drives DirectManipulation, which fills the touchpad delta
	const TouchpadDelta tp = take_touchpad_delta();
	const float twist = take_twist_degrees();

	if (!ImGui::GetIO().WantCaptureMouse)
	{
		camera_.rotate(-twist / camera_.m_rotation_step_);   // the world turns with your fingers

		const bool shift = sf::Keyboard::isKeyPressed(sf::Keyboard::Key::LShift)
			|| sf::Keyboard::isKeyPressed(sf::Keyboard::Key::RShift);
		if (shift)
			camera_.rotate(tp.pan_y / k_touchpad_rotate_px);
		else
		{
			if (tp.pan_x != 0.f || tp.pan_y != 0.f)
			{
				camera_.pan_pixels(sf::Vector2f{ -tp.pan_x, -tp.pan_y } * camera_.m_touchpad_pan_gain_);

				const bool pinching = std::abs(tp.zoom - 1.f) > 0.001f;
				const bool real_pan = std::abs(tp.pan_x) > 0.5f || std::abs(tp.pan_y) > 0.5f;
				if (!pinching && twist == 0.f && real_pan)
					m_follow_pause_ = k_follow_pause_s;
			}
			camera_.zoom_factor(std::pow(tp.zoom, camera_.m_touchpad_zoom_gain_));
		}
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