#include "../context/sim_command.h"
#include "../context/sim_snapshot.h"
#include "../settings/settings.h"
#include "../simulation.h"
#include <imgui-SFML.h>
#include <implot.h>
#include <iostream>
#include <mutex>
#include <ostream>
#include <SFML/Graphics/Color.hpp>
#include <SFML/Graphics/Image.hpp>
#include <SFML/Graphics/RenderTexture.hpp>
#include <SFML/Graphics/Sprite.hpp>
#include <SFML/Graphics/Texture.hpp>
#include <SFML/System/Vector2.hpp>
#include <SFML/Window/Mouse.hpp>
#include <thread>
#include <Utils/random/random.h>
#include <world/world_border.h>
#include <world/world_settings.h>

#include <cmath>

#ifdef _WIN32
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <dwmapi.h>
#include <Windows.h>
#pragma comment(lib, "dwmapi.lib")
#endif
#include <algorithm>
#include <cstdint>
#include <SFML/Window/VideoMode.hpp>
#include <SFML/Window/WindowEnums.hpp>
#include <Utils/Graphics/organism_overlay/organism_overlay.h>

#ifdef _WIN32
namespace
{
	// Colours match the ImGui theme: WindowBg, title Text, SliderGrab accent
	void style_native_titlebar(HWND hwnd)
	{
		constexpr DWORD ATTR_DARK_MODE = 20; // Win10 20H1+
		constexpr DWORD ATTR_CORNER = 33; // Win11
		constexpr DWORD ATTR_BORDER_COLOR = 34; // Win11
		constexpr DWORD ATTR_CAPTION_COLOR = 35; // Win11
		constexpr DWORD ATTR_TEXT_COLOR = 36; // Win11

		const BOOL     dark = TRUE;
		const int      corner = 2;                    // DWMWCP_ROUND
		const COLORREF border = RGB(89, 158, 235);
		const COLORREF caption = RGB(18, 18, 26);
		const COLORREF text = RGB(184, 214, 255);

		DwmSetWindowAttribute(hwnd, ATTR_DARK_MODE, &dark, sizeof(dark));
		DwmSetWindowAttribute(hwnd, ATTR_CORNER, &corner, sizeof(corner));
		DwmSetWindowAttribute(hwnd, ATTR_BORDER_COLOR, &border, sizeof(border));
		DwmSetWindowAttribute(hwnd, ATTR_CAPTION_COLOR, &caption, sizeof(caption));
		DwmSetWindowAttribute(hwnd, ATTR_TEXT_COLOR, &text, sizeof(text));
	}
}
#endif

namespace { constexpr float k_camera_follow_rate = 6.f; }  // per second, see note below

namespace
{
	constexpr float k_backdrop_ref_ips = 60.f;   // iterations per second that feels like speed 1.0
	constexpr float k_backdrop_max_speed = 8.f;
	constexpr float k_backdrop_ease = 1.f;       // per second: how fast the speed follows the sim rate
}

float Simulation::backdrop_dt(const SimSnapshot& snap, const float dt)
{
	float ips = snap.world_toggles.paused ? 0.f : snap.world_stats.iterations_per_second;
	if (!std::isfinite(ips)) ips = 0.f;

	const float target = std::clamp(ips / k_backdrop_ref_ips, 0.f, k_backdrop_max_speed);
	m_backdrop_speed_ += (target - m_backdrop_speed_) * (1.f - std::exp(-k_backdrop_ease * std::min(dt, 0.1f)));
	return dt * m_backdrop_speed_;
}

void Simulation::run_simulation()
{
	std::cout << "[simulation] Starting run loop...\n";

	t_role = ThreadRole::Render;
	publish_input();

	t_role = ThreadRole::Sim;     // first frame runs on this thread
	update_one_frame();
	t_role = ThreadRole::Render;

	m_sim_thread_ = std::thread([this]
		{
			t_role = ThreadRole::Sim;
			try
			{
				m_world_.get_food_manager()->initial_iterations();
				while (running)
					update_one_frame();
			}
			catch (...) { m_sim_error_ = std::current_exception(); running = false; }
		});
	std::cout << "[simulation] Update thread started.\n";

	while (running)
	{
		handle_events();
		manage_rendering_frame_rate();
		render();
		check_end_of_sim_conditions();
	}

	m_sim_thread_.join();            // join first: print_end reads World
	print_end_of_sim_conditions();
	ImPlot::DestroyContext();        // before ImGui::SFML::Shutdown
	ImGui::SFML::Shutdown();

	if (m_sim_error_)
	{
		try { std::rethrow_exception(m_sim_error_); }
		catch (const std::exception& e) { std::cerr << "[FATAL]: sim thread: " << e.what() << '\n'; throw; }
	}
}

void Simulation::update_one_frame()
{
	ARIA_ASSERT_ROLE(Sim);
	manage_updating_frame_rate();
	resolve_modifications();

	const InputState input = m_input_.load();
	SimSnapshot* snap = nullptr;
	if (!m_sim_buffer_.has_new_frame())
		snap = &m_sim_buffer_.get_write_buffer();

	m_world_.update(snap, input);
	if (snap)
	{
		fill_snapshot(*snap, input);
		m_sim_buffer_.publish();
	}

	if (m_world_.get_cell_manager()->extinction_event)
		running = false;
}

void Simulation::resolve_modifications()
{
	std::queue<SimCommand> pending;
	{
		std::lock_guard lock(m_cmd_mutex);
		pending.swap(m_commands);
	}
	for (; !pending.empty(); pending.pop())   // handlers run unlocked
	{
		SimCommand& cmd = pending.front();
		switch (cmd.section)
		{
		case CommandSection::SimulationEvent:   handle_simulation_event(cmd); break;
		case CommandSection::WorldEvent:        m_world_.handle_world_event(cmd); break;
		case CommandSection::CellManagerEvent:  m_world_.get_cell_manager()->handle_cell_manager_event(cmd); break;
		case CommandSection::FoodManagerEvent:  m_world_.get_food_manager()->handle_food_manager_event(cmd); break;
		}
	}
}

void Simulation::push_command(SimCommand cmd)
{
	std::lock_guard lock(m_cmd_mutex);
	m_commands.push(std::move(cmd));
}

void Simulation::publish_input()
{
	constexpr float k_pad = 150.f;   // largest cell radius

	const sf::Vector2i size = static_cast<sf::Vector2i>(m_window_.getSize());
	const sf::Vector2f corners[4] = { camera_.pixel_to_world({ 0, 0 }), camera_.pixel_to_world({ size.x, 0 }),
		camera_.pixel_to_world({ 0, size.y }), camera_.pixel_to_world(size) };

	sf::Vector2f lo = corners[0], hi = corners[0];
	for (const sf::Vector2f& c : corners)
	{
		lo = { std::min(lo.x, c.x), std::min(lo.y, c.y) };
		hi = { std::max(hi.x, c.x), std::max(hi.y, c.y) };
	}

	InputState in;
	in.world_mouse = camera_.get_world_mouse_pos();
	in.visible_world = { { lo.x - k_pad, lo.y - k_pad },{ hi.x - lo.x + 2.f * k_pad, hi.y - lo.y + 2.f * k_pad } };

	in.zoom = camera_.get_current_zoom();
	in.right_down = sf::Mouse::isButtonPressed(sf::Mouse::Button::Right) && !ImGui::GetIO().WantCaptureMouse;
	in.rendering_frame_rate = render_state_.rendering_frame_rate;
	in.max_frame_rate_rendering = render_state_.max_frame_rate_rendering;
	in.total_time_elapsed = render_state_.total_time_elapsed;

	m_last_input_ = in;
	m_input_.store(in);
}

void Simulation::camera_follow(const SimSnapshot& snap, float dt)
{
	if (m_follow_pause_ > 0.f)
	{
		m_follow_pause_ -= dt;
		return;
	}

	const SelectionKind kind = selection_kind(snap);
	const bool right_drag = m_last_input_.right_down && snap.world_stats.mouse_mode == -1;
	if (kind == SelectionKind::None || right_drag)
		return;

	const auto& tracker = snap.protozoa_tracker;
	sf::Vector2f target = tracker.position;

	if (kind == SelectionKind::Food)
		target = snap.food_tracker.body.get_pos();
	else if (kind == SelectionKind::Matter)
		target = snap.matter_tracker.body.get_pos();
	else if (OrganismOverlaySettings::follow_cell)
		for (size_t i = 0; i < tracker.cells.size() && i < tracker.bodies.size(); ++i)
			if (static_cast<int>(tracker.cells[i].id_) == OrganismOverlaySettings::focus_cell)
				target = tracker.bodies[i].get_pos();

	const float a = 1.f - std::exp(-k_camera_follow_rate * std::min(dt, 0.1f));
	const sf::Vector2f c = camera_.m_view_.getCenter();
	camera_.m_view_.setCenter(c + (target - c) * a);
	camera_.update_window_view();
}

void Simulation::update_tab_selection(const SimSnapshot& snap)
{
	const SelectionKind kind = selection_kind(snap);
	const int id = snap.protozoa_tracker.selected_id;

	if (id != m_prev_selected_id_)
		OrganismOverlaySettings::focus_cell = id;   // the clicked cell, or -1

	if (kind != m_prev_kind_)
	{
		if (kind == SelectionKind::None)
			m_control_panel_.select_tab(TabId::Simulation);
		else if (m_prev_kind_ == SelectionKind::None)
			m_control_panel_.select_tab(TabId::Organism);
	}

	m_prev_selected_id_ = id;
	m_prev_kind_ = kind;
}

void Simulation::render()
{
	ARIA_ASSERT_ROLE(Render);
	const SimSnapshot& snap = m_sim_buffer_.begin_read();
	const float dt = static_cast<float>(rendering_clock_.get_delta_time());
	render_state_.total_time_elapsed += dt;

	update_tab_selection(snap);
	camera_follow(snap, dt);

	const ImagingStyle imaging = m_imaging_.update(dt);
	m_imaging_style_ = imaging;
	m_lens_focus_.kick(m_imaging_.consume_focus_kick());

	const float zoom = camera_.get_current_zoom();
	const float focus_depth = m_lens_focus_.update(zoom, dt);

	const auto byte = [](const float v) { return static_cast<std::uint8_t>(std::clamp(v, 0.f, 1.f) * 255.f + 0.5f); };
	const sf::Color clear = imaging.override_clear ? sf::Color(byte(imaging.clear.r), byte(imaging.clear.g), byte(imaging.clear.b)) : window_color;
	m_window_.clear(clear);

	ImagingStyle lens_style = imaging;

	if (toggles_.m_rendering_)
	{
		const float tilt = camera_.get_tilt();
		sf::RenderTexture* flat = tilt > 0.f ? m_plate_.begin(m_window_.getSize(), camera_.m_view_, zoom, tilt, clear) : nullptr;
		sf::RenderTarget& target = flat ? static_cast<sf::RenderTarget&>(*flat) : m_window_;

		// if the flat texture is unavailable, ease the tilt off so that input matches what is on screen
		if (tilt > 0.f && !flat && m_window_.getSize().x > 0 && m_window_.getSize().y > 0)
			PlateSettings::enabled = false;

		const sf::Vector2f pivot = flat ? m_plate_.pivot() : sf::Vector2f(m_window_.getSize()) * 0.5f;
		m_backdrop_.update(m_window_.getSize(), target.getSize(), pivot, camera_.m_view_.getCenter(), zoom, backdrop_dt(snap, dt), focus_depth, imaging,
			camera_.get_current_rotation());

		m_backdrop_.draw_back(target);

		m_world_.set_border_alpha(flat ? 1.f - std::clamp(tilt / PlateSettings::angle_deg, 0.f, 1.f) : 1.f);
		m_world_.render(target, snap, camera_.get_world_mouse_pos());
		m_backdrop_.draw_front(target);

		const Dish dish{ snap.world_center, snap.world_radius, camera_.m_view_.getCenter(), zoom,
	camera_.get_current_rotation(), clear };
		if (flat && m_plate_.present(m_window_, tilt, m_post_fx_, imaging, dish))
			lens_style.mode = ImagingMode::Standard;   // already applied to the specimen

		m_backdrop_.draw_lens(m_window_);
	}

	m_post_fx_.apply(m_window_, zoom, render_state_.total_time_elapsed, m_lens_focus_.world_defocus(), lens_style);
	handle_imGUI(snap, dt);
	m_sim_buffer_.end_read();

	if (!toggles_.hide_panels)
		ImGui::SFML::Render(m_window_);
	m_window_.display();
	publish_input();
}

void Simulation::fill_snapshot(SimSnapshot& snap, const InputState& input)
{
	snap.sim_stats = sim_state_;                       // sim-owned fields
	snap.sim_stats.camera_zoom = input.zoom;           // render-owned, forwarded
	snap.sim_stats.mouse_pos_x = input.world_mouse.x;
	snap.sim_stats.mouse_pos_y = input.world_mouse.y;
	snap.sim_stats.rendering_frame_rate = input.rendering_frame_rate;
	snap.sim_stats.max_frame_rate_rendering = input.max_frame_rate_rendering;
	snap.sim_stats.total_time_elapsed = input.total_time_elapsed;
	snap.history = m_world_.get_population_history();  // Phase 2 (19)
	snap.world_center = m_world_.get_world_border().center_;
	snap.world_radius = m_world_.get_world_border().bounds_radius;
}




Simulation::Simulation() : m_world_(&m_window_)
{
	window_color = Random::rand_val_in_vector(bg_colors);

	m_window_.setVerticalSyncEnabled(vsync);

	set_icon();

	install_wheel_hook(m_window_.getNativeHandle());


	const float rad = WorldSettings::bounds_radius;
	camera_.set_initial_zoom(0.1f, sf::Vector2f{ rad, rad });

	init_imGUI();

	if (!m_post_fx_.init())
		std::cerr << "[ERROR]: post-process shader failed to load, microscope effects disabled\n";

	if (!m_backdrop_.init())
		std::cerr << "[ERROR]: depth backdrop atlas failed to build, backdrop disabled\n";

	if (!m_plate_.init())
		std::cerr << "[ERROR]: plate view shader failed to load, tilt disabled\n";

	// The simulation is designed to run at 30 iterations per second
	sim_state_.max_frame_rate_updating = SimulationSettings::initial_frame_rate_updating;
	render_state_.max_frame_rate_rendering = SimulationSettings::initial_frame_rate_rendering;
	updating_clock_.set_target_fps(sim_state_.max_frame_rate_updating);
	rendering_clock_.set_target_fps(render_state_.max_frame_rate_rendering);

	std::cout << "[startup] Simulation components ready.\n";
}

void Simulation::set_icon()
{
	sf::Image icon;
	if (icon.loadFromFile("media/icon.png"))
	{
		sf::Texture tex;
		tex.loadFromImage(icon);
		tex.setSmooth(true);                      // bilinear filtering, avoids blocky pixels

		const float zoom = 2.8f;
		sf::Vector2u size = icon.getSize();

		// SFML 3:
		sf::RenderTexture rt(size);
		sf::Sprite sprite(tex);
		sprite.setOrigin({ size.x / 2.f, size.y / 2.f });
		sprite.setPosition({ size.x / 2.f, size.y / 2.f });
		sprite.setScale({ zoom, zoom });

		rt.clear(sf::Color::Transparent);
		rt.draw(sprite);
		rt.display();

		sf::Image zoomed = rt.getTexture().copyToImage();
		m_window_.setIcon(zoomed.getSize(), zoomed.getPixelsPtr());   // SFML 2: (x, y, ptr)
	}
}

void Simulation::check_end_of_sim_conditions()
{
	// If a maximum simulation time is set (non-zero), check if the total elapsed time has exceeded it. If so, stop the simulation.
	bool time_stop_condition = (max_simulation_time != 0.f && render_state_.total_time_elapsed > max_simulation_time);
	bool frame_stop_condition = (max_iterations != 0 && m_world_.get_statistics().iterations_ >= max_iterations);
	if (time_stop_condition || frame_stop_condition)
		running = false;
}

void Simulation::print_end_of_sim_conditions()
{
	std::cout << "End of Sim Statistics\n";
	std::cout << "total time elapsed: " << render_state_.total_time_elapsed << " seconds" << std::endl;
	std::cout << "total iterations: " << m_world_.get_statistics().iterations_ << std::endl;
	std::cout << "Cells " << m_world_.get_cell_count() << std::endl;
	std::cout << "Food " << m_world_.get_food_count() << std::endl;
}


void Simulation::manage_rendering_frame_rate()
{
	rendering_clock_.tick();
	rendering_clock_.limit_frame_rate();

	render_state_.rendering_frame_rate = (float)rendering_clock_.get_average_frame_rate();
}

void Simulation::manage_updating_frame_rate()
{
	// This is how the frame rate is limited to the desired fps
	updating_clock_.tick();
	updating_clock_.limit_frame_rate();

	sim_state_.updating_frame_rate = (float)updating_clock_.get_average_frame_rate();
}


void Simulation::toggle_fullscreen()
{
	if (!m_fullscreen_) // leaving windowed: remember geometry
	{
		m_windowed_size_ = m_window_.getSize();
		m_windowed_pos_ = m_window_.getPosition();
	}
	m_fullscreen_ = !m_fullscreen_;
	recreate_window();
}

void Simulation::toggle_titlebar()
{
	if (m_fullscreen_)
	{
		// fullscreen -> windowed with titlebar, restoring the saved geometry
		m_fullscreen_ = false;
		m_titlebar_ = true;
		recreate_window();
		return;
	}

	m_windowed_size_ = m_window_.getSize();
	m_windowed_pos_ = m_window_.getPosition();
	m_titlebar_ = !m_titlebar_;
	recreate_window();
}

void Simulation::recreate_window()
{
	constexpr const char* title = "Project ARIA";

	if (m_fullscreen_)
	{
		m_window_.create(sf::VideoMode::getDesktopMode(), title, sf::Style::None, sf::State::Fullscreen);
	}
	else
	{
		const sf::Vector2u desktop = sf::VideoMode::getDesktopMode().size;

		sf::Vector2u size = m_windowed_size_;
		if (size.x == 0 || size.y == 0)
			size = getAdjustedVideoMode().size;

		if (m_titlebar_) // leave room for the frame and taskbar
		{
			size.x = std::min(size.x, desktop.x - 20u);
			size.y = std::min(size.y, desktop.y - 100u);
		}

		const std::uint32_t style = m_titlebar_ ? sf::Style::Default : sf::Style::None;
		m_window_.create(sf::VideoMode(size), title, style, sf::State::Windowed);

		sf::Vector2i pos = m_windowed_pos_;
		pos.x = std::max(pos.x, 0);
		pos.y = std::max(pos.y, 0);
		m_window_.setPosition(pos);
#ifdef _WIN32
		if (m_titlebar_)
			style_native_titlebar(m_window_.getNativeHandle());
#endif
	}

	m_window_.setVerticalSyncEnabled(vsync);
	set_icon();
	install_wheel_hook(m_window_.getNativeHandle());

	camera_.update_window_view(); // create() resets the view
}