#pragma once
#include "../world/world.h"
#include "imgui/control_panel/control_panel.h"
#include "imgui/tabs/graphs/population_history.h"
#include "settings/settings.h"


#include "../Utils/custom_clock.h"
#include "../Utils/Graphics/camera/camera.hpp"

#include "context/latest_value.h"
#include "context/thread_role.h"
#include <exception>

#include <implot.h>

#include "../Utils/Graphics/microscope/imaging/imaging_controller.h"

#include "context/sim_command.h"
#include "context/sim_snapshot.h"
#include "context/triple_buffer.h"
#include <atomic>
#include <cstdint>
#include <iostream>
#include <managers/cell_manager/cell_manager_settings.h>
#include <mutex>
#include <queue>

#include <SFML/Graphics/RenderWindow.hpp>
#include <SFML/System/Vector2.hpp>
#include <SFML/Window/Event.hpp>
#include <SFML/Window/Keyboard.hpp>
#include <SFML/Window/VideoMode.hpp>
#include <SFML/Window/WindowEnums.hpp>
#include <thread>


#include "../Utils/Graphics/microscope/hud/microscope_hud.h"
#include "../Utils/Graphics/microscope/post_fx/post_fx.h"
#include "../Utils/Graphics/microscope/lens/lens_focus_controller.h"
#include "../Utils/Graphics/microscope/backdrop/depth_backdrop.h"

#include "../Utils/Graphics/camera/wheel_input.h"
#include "../Utils/Graphics/camera/twist_input.h"
#include "../Utils/Graphics/camera/plate_view.h"


class Simulation : SimulationSettings
{
	SimulationToggles toggles_{};

	static sf::VideoMode getAdjustedVideoMode()
	{
		sf::VideoMode desktop = sf::VideoMode::getDesktopMode();
		return sf::VideoMode({ (unsigned)(desktop.size.x * window_resize_shrinkage),
							   (unsigned)(desktop.size.y * window_resize_shrinkage) });
	}

	// Window mode
	bool         m_fullscreen_ = false;
	bool         m_titlebar_ = false;
	sf::Vector2u m_windowed_size_{};
	sf::Vector2i m_windowed_pos_{};

	// Handshake so the sim thread isn't touching the window while it's recreated


	sf::VideoMode   videoMode = full_screen ? sf::VideoMode::getDesktopMode() : getAdjustedVideoMode();
	std::uint32_t   windowStyle = sf::Style::None;
	sf::RenderWindow m_window_{ videoMode, "Project ARIA", windowStyle };

	CustomClock<frame_smoothing> updating_clock_{ initial_frame_rate_updating };
	CustomClock<frame_smoothing> rendering_clock_{ initial_frame_rate_rendering };

	Camera camera_{ &m_window_, 1.f };
	PostFx m_post_fx_;
	LensFocus m_lens_focus_;
	DepthBackdrop m_backdrop_;
	ImagingController m_imaging_;
	ImagingStyle m_imaging_style_{};
	PlateView m_plate_;

	float m_backdrop_speed_ = 1.f;
	float backdrop_dt(const SimSnapshot& snap, float dt);

	World           m_world_{};
	ControlPanel    m_control_panel_;
	

	SimulationStatistics sim_state_{};

	bool  tracking = false;

	ImPlotColormap m_plot_colormap_{};

	// Multithreading
	int max = static_cast<int>(CellManagerSettings::max_cells);
	TripleBuffer<SimSnapshot> m_sim_buffer_{ max }; // sim -> render (lock-free)

	// render → sim  (low frequency, mutex protected)
	std::mutex             m_cmd_mutex{};
	std::queue<SimCommand> m_commands{};

	std::thread m_sim_thread_;
	std::atomic<bool> running{ true };


	LatestValue<InputState> m_input_;
	InputState m_last_input_{};              // render-owned copy of the last published input
	SimulationStatistics render_state_{};    // render-owned; sim_state_ is now sim-owned
	std::vector<SimCommand> m_render_commands_;
	std::exception_ptr m_sim_error_;

	int m_prev_selected_id_ = -1;
	SelectionKind m_prev_kind_ = SelectionKind::None;

	float m_trackpad_until_ = 0.f;   // render time until which wheel events count as a trackpad gesture
	float m_follow_pause_ = 0.f;     // seconds left during which camera follow is suspended after a pan


public:
	Simulation();
	void set_icon();
	~Simulation()
	{
		std::cout << "[INFO]: Simulation destructor called, shutting down threads and ImGui context.\n";
		if (m_sim_thread_.joinable()) {
			m_sim_thread_.join(); // Ensure the thread is joined before destruction
		}
	}
	void run_simulation();

	void check_end_of_sim_conditions();

	void print_end_of_sim_conditions();
	void quit();

private:
	void init_imGUI();
	void update_one_frame();
	void handle_imGUI(const SimSnapshot& snapshot, float dt);
	void extinction_popup();
	void render();
	void manage_rendering_frame_rate();
	void manage_updating_frame_rate();
	void resolve_modifications();

	// window management
	void toggle_fullscreen();
	void toggle_titlebar();
	void recreate_window();

	// events
	void handle_events();
	void handle_left_release();
	void handle_keyboard_events(const sf::Keyboard::Key& event_key_code);

	void handle_wheel(const WheelEvent& e);

	void handle_simulation_event(SimCommand& cmd);


	void fill_snapshot(SimSnapshot& snapshot, const InputState& input);
	void camera_follow(const SimSnapshot& snap, float dt);
	void update_tab_selection(const SimSnapshot& snap);
	void publish_input();
	void push_command(SimCommand cmd);
	void handle_render_command(const SimCommand& cmd);
	void handle_left_click(const sf::Vector2f& world_pos);
	void dispatch_event(const sf::Event& event);
};