#pragma once

#include <SFML/Graphics/View.hpp>
#include <SFML/System/Vector2.hpp>
#include <chrono>
#include <optional>

namespace sf { class RenderWindow; }

class Camera
{
public:
	sf::View m_view_{};

	float m_pan_friction_ = 8.0f;   // lower = slides longer after release
	float m_pan_lerp_ = 10.0f;      // lower = more lag when starting/changing direction

	float m_min_zoom_ = 0.001f;
	float m_max_zoom_ = 10000.f;

	float m_rotation_step_ = 9.f;         // degrees per scroll notch
	float m_smooth_rotate_speed_ = 6.f;    // same feel as zoom: higher = snappier

	float m_trackpad_pan_px_ = 60.f;   // screen pixels per scroll notch for two finger pan; negative flips the direction
	float m_pinch_zoom_gain_ = 1.f;    // scales trackpad pinch zoom

	float m_pan_smooth_speed_ = 30.f;

	float m_touchpad_pan_gain_ = 1.f;
	float m_touchpad_zoom_gain_ = 1.f;   // exponent on the pinch scale ratio, > 1 = more sensitive

	float m_tilt_ = 0.f;

private:
	using cam_clock = std::chrono::steady_clock;
	cam_clock::time_point m_last_update_ = cam_clock::now();

	sf::RenderWindow* m_window_ = nullptr;


	// zoom
	float m_current_zoom_ = 1.f;
	float m_target_zoom_ = 1.f;
	float m_zoom_strength_ = 0.09f;
	float m_smooth_zoom_speed_ = 8.0f;

	float m_current_rotation_ = 0.f;   // degrees
	float m_target_rotation_ = 0.f;

	// pan
	sf::Vector2f m_mouse_prev_{};
	sf::Vector2f m_pan_velocity_{};

	sf::Vector2f m_pending_pan_px_{};

	bool m_is_panning_ = false;

	sf::Vector2f m_zoom_anchor_{};
	bool m_zoom_anchor_is_mouse_ = true;
	bool m_zoom_has_anchor_ = false;


public:
	explicit Camera(sf::RenderWindow* window_ptr, float scale = 1.f);

	void set_initial_position(const sf::Vector2f position);

	float get_current_zoom() const { return m_current_zoom_; }

	// Window pixel -> the pixel it would be on the untilted plane. Unchanged when the tilt is 0.
	sf::Vector2f pixel_to_flat(sf::Vector2f pixel) const;

	// World point -> window pixel, tilt included. Empty if it is behind the eye.
	[[nodiscard]] std::optional<sf::Vector2f> world_to_pixel(sf::Vector2f world) const;

	float get_tilt() const { return m_tilt_; }

	// call at the start of each frame, before event handling
	void update();

	void zoom_factor(float factor);   // multiplies the target zoom, anchored at the cursor like zoom()

	// Moves the view by a distance in screen pixels (what two finger pan produces)
	void pan_pixels(sf::Vector2f screen_delta);

	// Instantly sets zoom (and optionally center) with no smoothing.
	// Use once after construction to establish the starting view.
	void set_initial_zoom(float zoom_level, std::optional<sf::Vector2f> center = std::nullopt);

	// smoothly sets zoom to an absolute level. If 'center' is given, the view
	// also smoothly pans so that world point becomes the view center.
	void set_zoom(float zoom_level, std::optional<sf::Vector2f> center = std::nullopt);

	// shift + scroll: turns the view around the world point under the cursor, eased like zoom
	void rotate(float scroll_delta);
	void reset_rotation();   // eases back to upright by the shortest way
	float get_current_rotation() const { return m_current_rotation_; }   // degrees

	void begin_pan() { m_is_panning_ = true; }
	void end_pan() { m_is_panning_ = false; }

	void zoom(float scroll_delta);

	sf::Vector2f get_world_mouse_pos() const;
	sf::Vector2f pixel_to_world(sf::Vector2i pixel) const;
	void update_window_view() const;

	template<typename T>
	sf::Vector2f window_pos_to_world_pos(const sf::Vector2<T> window_pos) const
	{
		return pixel_to_world(static_cast<sf::Vector2i>(window_pos));
	}

	// Runs fn with the window's default (screen-space) view, then restores the camera view.
	template<typename F>
	void call_draw_at_absolute_position(F&& fn)
	{
		const sf::View saved = enter_absolute_view();
		fn();
		leave_absolute_view(saved);
	}

private:
	sf::View enter_absolute_view();
	void leave_absolute_view(const sf::View& saved);

	void apply_zoom(float z);
	void smooth_zoom(float dt);

	void apply_rotation(float degrees);
	void smooth_rotate(float dt);
};