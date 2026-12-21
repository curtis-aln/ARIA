#include "camera.hpp"

#include <SFML/Graphics/Rect.hpp>
#include <SFML/Graphics/RenderWindow.hpp>
#include <SFML/Window/Mouse.hpp>
#include <algorithm>
#include <cmath>

#include "plate_projection.h"

Camera::Camera(sf::RenderWindow* window_ptr, const float scale)
	: m_window_(window_ptr), m_current_zoom_(scale), m_target_zoom_(scale)
{
	const auto dims = sf::Vector2f(m_window_->getSize());
	m_view_ = sf::View(sf::Rect<float>{ { 0.f, 0.f }, { dims.x, dims.y } });
	m_view_.setSize(dims / m_current_zoom_);
	update_window_view();
}

void Camera::update()
{
	const auto now = cam_clock::now();
	const float dt = std::min(std::chrono::duration<float>(now - m_last_update_).count(), 0.1f); // clamp hitches
	m_last_update_ = now;

	const sf::Vector2f mouse_pos = sf::Vector2f(sf::Mouse::getPosition(*m_window_));
	const sf::Vector2f raw_delta = pixel_to_flat(mouse_pos) - pixel_to_flat(m_mouse_prev_);
	m_mouse_prev_ = mouse_pos;

	if (dt > 0.f)
	{
		if (m_is_panning_)
		{
			const sf::Vector2f target_vel = raw_delta / dt;               // px/s
			const float a = 1.f - std::exp(-m_pan_lerp_ * dt);            // frame-rate independent lerp
			m_pan_velocity_ += (target_vel - m_pan_velocity_) * a;
		}
		else
		{
			m_pan_velocity_ *= std::exp(-m_pan_friction_ * dt);           // frame-rate independent decay
		}

		m_view_.move((-m_pan_velocity_ * dt / m_current_zoom_).rotatedBy(m_view_.getRotation()));
	}

	if (dt > 0.f && m_pending_pan_px_ != sf::Vector2f{})
	{
		const float a = 1.f - std::exp(-m_pan_smooth_speed_ * dt);
		sf::Vector2f step = m_pending_pan_px_ * a;
		if (step.lengthSquared() < 0.0001f)
			step = m_pending_pan_px_;   // finish the last fraction of a pixel
		m_pending_pan_px_ -= step;
		m_view_.move((step / m_current_zoom_).rotatedBy(m_view_.getRotation()));
	}

	const float tilt_target = PlateSettings::enabled ? PlateSettings::angle_deg : 0.f;
	m_tilt_ += (tilt_target - m_tilt_) * (1.f - std::exp(-6.f * dt));
	if (std::abs(tilt_target - m_tilt_) < 0.05f)
		m_tilt_ = tilt_target;

	smooth_zoom(dt);
	smooth_rotate(dt);
	update_window_view();
}

sf::Vector2f Camera::pixel_to_flat(const sf::Vector2f pixel) const
{
	if (m_tilt_ <= 0.f)
		return pixel;

	const sf::Vector2f size(m_window_->getSize());
	const sf::Vector2f half = size * 0.5f;
	return half + plate::Projection::make(m_tilt_, size.y).unproject(pixel - half);
}

std::optional<sf::Vector2f> Camera::world_to_pixel(const sf::Vector2f world) const
{
	const sf::Vector2f size(m_window_->getSize());
	sf::Vector2f q = (world - m_view_.getCenter()).rotatedBy(-m_view_.getRotation()) * m_current_zoom_;
	if (m_tilt_ > 0.f)
	{
		const plate::Projection p = plate::Projection::make(m_tilt_, size.y);
		if (p.dist - q.y * p.sin_t < 0.1f * p.dist)
			return std::nullopt;
		q = p.project(q);
	}
	return size * 0.5f + q;
}

void Camera::zoom_factor(const float factor)
{
	if (!(factor > 0.f) || factor == 1.f)
		return;

	m_zoom_anchor_is_mouse_ = true;
	m_target_zoom_ = std::clamp(m_target_zoom_ * factor, m_min_zoom_, m_max_zoom_);
}

void Camera::set_initial_zoom(const float zoom_level, const std::optional<sf::Vector2f> center)
{
	m_current_zoom_ = zoom_level;
	m_target_zoom_ = zoom_level;
	m_zoom_anchor_is_mouse_ = false;
	m_zoom_has_anchor_ = false;

	m_view_.setSize(sf::Vector2f(m_window_->getSize()) / m_current_zoom_);

	if (center)
		m_view_.setCenter(*center);

	update_window_view();
}

void Camera::set_zoom(const float zoom_level, const std::optional<sf::Vector2f> center)
{
	m_target_zoom_ = std::clamp(zoom_level, m_min_zoom_, m_max_zoom_);
	m_zoom_anchor_is_mouse_ = false;
	m_zoom_has_anchor_ = center.has_value();
	if (center)
		m_zoom_anchor_ = *center;
}

void Camera::zoom(const float scroll_delta)
{
	if (scroll_delta == 0.f)
		return;

	m_zoom_anchor_is_mouse_ = true;
	m_target_zoom_ = std::clamp(m_target_zoom_ * std::pow(1.f + m_zoom_strength_, scroll_delta),
		m_min_zoom_, m_max_zoom_);
}

sf::Vector2f Camera::get_world_mouse_pos() const
{
	return pixel_to_world(sf::Mouse::getPosition(*m_window_));
}

sf::Vector2f Camera::pixel_to_world(const sf::Vector2i pixel) const
{
	if (m_tilt_ <= 0.f)
		return m_window_->mapPixelToCoords(pixel, m_view_);   // flat view behaves as before

	const sf::Vector2f half = sf::Vector2f(m_window_->getSize()) * 0.5f;
	const sf::Vector2f q = pixel_to_flat(sf::Vector2f(pixel)) - half;
	return m_view_.getCenter() + (q / m_current_zoom_).rotatedBy(m_view_.getRotation());
}

void Camera::update_window_view() const
{
	m_window_->setView(m_view_);
}

sf::View Camera::enter_absolute_view()
{
	const sf::View saved = m_window_->getView();
	m_window_->setView(m_window_->getDefaultView());
	return saved;
}

void Camera::leave_absolute_view(const sf::View& saved)
{
	m_window_->setView(saved);
}

// sets the zoom level; if the zoom is mouse-anchored, keeps the world point under the cursor fixed
void Camera::apply_zoom(const float z)
{
	const sf::Vector2f before = get_world_mouse_pos();
	m_current_zoom_ = z;
	m_view_.setSize(sf::Vector2f(m_window_->getSize()) / z);
	if (m_zoom_anchor_is_mouse_)
		m_view_.move(before - get_world_mouse_pos());
}

void Camera::smooth_zoom(const float dt)
{
	// relative tolerance: 0.01% of the target, so it behaves the same at 0.03x and 30x
	const bool zoom_settled = std::abs(m_current_zoom_ - m_target_zoom_) < 1e-4f * m_target_zoom_;
	const bool anchor_active = m_zoom_has_anchor_ && !m_zoom_anchor_is_mouse_;

	if (zoom_settled && !anchor_active)
	{
		if (m_current_zoom_ != m_target_zoom_)
			apply_zoom(m_target_zoom_);   // snap the last 0.01% so zoom ends exactly on target
		return;
	}

	// one frame-rate-independent factor shared by zoom and pan, so they finish together
	const float a = 1.f - std::exp(-m_smooth_zoom_speed_ * dt);

	if (!zoom_settled)
		apply_zoom(m_current_zoom_ * std::pow(m_target_zoom_ / m_current_zoom_, a));   // log-space lerp

	if (anchor_active)
	{
		const sf::Vector2f c = m_view_.getCenter();
		const sf::Vector2f new_c = c + (m_zoom_anchor_ - c) * a;
		m_view_.setCenter(new_c);

		const sf::Vector2f diff = m_zoom_anchor_ - new_c;
		if (std::abs(diff.x) < 0.5f && std::abs(diff.y) < 0.5f)
			m_zoom_has_anchor_ = false;
	}
}


void Camera::pan_pixels(const sf::Vector2f screen_delta)
{
	const sf::Vector2f cursor(sf::Mouse::getPosition(*m_window_));
	m_pan_velocity_ = {};   // drop any drag momentum so the two don't fight
	m_pending_pan_px_ += pixel_to_flat(cursor) - pixel_to_flat(cursor - screen_delta);
}

void Camera::rotate(const float scroll_delta)
{
	m_target_rotation_ += scroll_delta * m_rotation_step_;   // scroll up turns the world clockwise; flip the sign to reverse
}

void Camera::reset_rotation()
{
	m_target_rotation_ = std::round(m_current_rotation_ / 360.f) * 360.f;
}

// keeps the world point under the cursor fixed, like apply_zoom
void Camera::apply_rotation(const float degrees)
{
	m_current_rotation_ = degrees;
	m_view_.setRotation(sf::degrees(degrees));   // an sf::View turns about its own centre, which is the screen centre
}

void Camera::smooth_rotate(const float dt)
{
	const float diff = m_target_rotation_ - m_current_rotation_;
	if (std::abs(diff) < 0.01f)
	{
		if (diff != 0.f)
			apply_rotation(m_target_rotation_);   // snap the last hundredth of a degree

		const float turns = std::floor(m_target_rotation_ / 360.f) * 360.f;   // keep the numbers small, same orientation
		m_target_rotation_ -= turns;
		m_current_rotation_ -= turns;
		return;
	}

	const float a = 1.f - std::exp(-m_smooth_rotate_speed_ * dt);
	apply_rotation(m_current_rotation_ + diff * a);
}