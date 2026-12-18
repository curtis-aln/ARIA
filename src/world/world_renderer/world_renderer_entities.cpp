#include "world_renderer.h"

#include <chrono>
#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstdint>

#include <entities/body/body.h>
#include <entities/cell/cell.h>
#include <managers/cell_manager/cell_manager_settings.h>
#include <managers/cell_manager/organism_tracker/organism_tracker.h>

#include "../../Utils/Graphics/cell_look/cell_look.h"
#include "../../Utils/Graphics/utility_SFML.h" // draw_protozoa_bounding_box


namespace
{
	constexpr float body_min_zoom = 0.01f;           // below this the absorb and body layers are skipped
	constexpr float spring_min_zoom = 0.012f;        // below this springs aren't drawn at all
	constexpr float spring_curve_min_zoom = 0.08f;   // below this springs are drawn straight (curves aren't visible)

	// Ease - out: strong response near the centre(t≈0), tapering to zero
	// additional movement as the offset nears the outer edge of the ring (t≈1).
	inline float ease_out(float margin, float v)
	{
		if (margin <= 0.f)
			return 0.f;

		const float sign = (v < 0.f) ? -1.f : 1.f;
		const float t = std::clamp(std::abs(v) / margin, 0.f, 1.f);
		const float eased = 1.f - (1.f - t) * (1.f - t); // 1 - (1-t)^2
		return sign * eased * margin;
	}

	std::uint8_t to_byte(const float v) { return static_cast<std::uint8_t>(std::clamp(v + 0.5f, 0.f, 255.f)); }

	// Additive passes: the colour's alpha is the strength of the light, so scaling it scales the glow.
	void glow_colors(const std::vector<sf::Color>& src, const float gain, std::vector<sf::Color>& dst)
	{
		dst.resize(src.size());
		for (size_t i = 0; i < src.size(); ++i)
			dst[i] = { src[i].r, src[i].g, src[i].b, to_byte(static_cast<float>(src[i].a) * gain) };
	}

	// Same, with the colour pushed towards white: the membrane scatters more than the body does.
	void rim_colors_from_inner(const std::vector<sf::Color>& src, const float gain, const float whiten, std::vector<sf::Color>& dst)
	{
		const auto lift = [whiten](const std::uint8_t c) { return to_byte(static_cast<float>(c) + (255.f - static_cast<float>(c)) * whiten); };

		dst.resize(src.size());
		for (size_t i = 0; i < src.size(); ++i)
			dst[i] = { lift(src[i].r), lift(src[i].g), lift(src[i].b), to_byte(static_cast<float>(src[i].a) * gain) };
	}

	// Absorption is applied as dst *= 1 - rgb. Using the complement of the cell colour makes it keep the light of its own
	// colour and remove the rest, which is what a pigment does.
	void absorb_colors(const std::vector<sf::Color>& src, const float strength, std::vector<sf::Color>& dst)
	{
		const auto take = [](const std::uint8_t c, const float k) { return to_byte((255.f - static_cast<float>(c)) * k); };

		dst.resize(src.size());
		for (size_t i = 0; i < src.size(); ++i)
		{
			const float k = strength * static_cast<float>(src[i].a) * (1.f / 255.f);
			dst[i] = { take(src[i].r, k), take(src[i].g, k), take(src[i].b, k), 255 };
		}
	}

	void submit_batch(CircleBatchRenderer& renderer, const size_t count,
		const std::vector<sf::Vector2f>& positions, const std::vector<float>& radii,
		const std::vector<CellDeformation>* deformations, const ContactFans* fans, const bool apply_interior_shift)
	{
		renderer.set_size(count);
		renderer.set_positions(positions);
		renderer.set_radii(radii);
		renderer.set_deformations(deformations, apply_interior_shift);
		renderer.set_contact_fans(fans);
		renderer.update();
		renderer.render();
	}
}


// ─────────────────────────────────────────────────────────────────────────────
//  Protozoa
// ─────────────────────────────────────────────────────────────────────────────
void WorldRenderer::render_protozoa(const SimSnapshot& snapshot)
{
	using L = CellLookSettings;

	const auto& rd = snapshot.render;
	const size_t count = rd.positions.size();
	const float zoom = snapshot.sim_stats.camera_zoom;

	assert(rd.velocities.size() == count && rd.radii.size() == count);
	assert(rd.inner_colors.size() == count && rd.outer_colors.size() == count);

	const SoftBodySolver::Input input{ rd.ids, rd.ages, rd.positions, rd.velocities, rd.radii,
	static_cast<uint64_t>(snapshot.world_stats.iterations_), zoom };
	const bool soft_bodies_on = SoftBodySettings::enabled && soft_body_solver_.build(input, cell_deformations_, contact_fans_);
	const std::vector<CellDeformation>* deformations = soft_bodies_on ? &cell_deformations_ : nullptr;
	const ContactFans* fans = (soft_bodies_on && contact_fans_.any) ? &contact_fans_ : nullptr;
	const float rim_slide_scale = SoftBodySettings::enabled ? SoftBodySettings::rim_slide_scale : 1.f;

	// Absorption and the interior glow are skipped entirely when zoomed far out (cells are sub-pixel there).
	if (zoom >= body_min_zoom)
	{
		if (L::absorb > 0.f)
		{
			absorb_colors(rd.inner_colors, L::absorb, absorb_renderer_.color_buffer());
			submit_batch(absorb_renderer_, count, rd.positions, rd.radii, deformations, fans, true);
		}

		glow_colors(rd.inner_colors, L::body_glow, body_renderer_.color_buffer());
		submit_batch(body_renderer_, count, rd.positions, rd.radii, deformations, fans, true);
	}

	// The membrane is the outline: larger than the body, and slid opposite to the velocity so faster moving
	// protozoa get a trailing edge.
	const float outline_scale = CellManagerSettings::cell_outline_thickness;
	rim_radii_.resize(count);
	rim_positions_.resize(count);

	for (size_t i = 0; i < count; ++i)
	{
		const float base_radius = rd.radii[i];
		const float outer_radius = base_radius * outline_scale;
		const float margin = outer_radius - base_radius; // available slack in the outline ring

		const sf::Vector2f vel = rd.velocities[i];
		rim_positions_[i] = rd.positions[i] - rim_slide_scale * sf::Vector2f{ ease_out(margin, vel.x), ease_out(margin, vel.y) };
		rim_radii_[i] = outer_radius;
	}

	if (L::rim_uses_outer)
		glow_colors(rd.outer_colors, L::rim_glow, rim_renderer_.color_buffer());
	else
		rim_colors_from_inner(rd.inner_colors, L::rim_glow, L::rim_whiten, rim_renderer_.color_buffer());

	submit_batch(rim_renderer_, count, rim_positions_, rim_radii_, deformations, fans, false);
}


// ─────────────────────────────────────────────────────────────────────────────
//  Springs
// ─────────────────────────────────────────────────────────────────────────────
void WorldRenderer::render_tendons(const SimSnapshot& snapshot)
{
	// We dont render springs if the camera is zoomed out too far
	const float zoom = snapshot.sim_stats.camera_zoom;
	if (zoom < spring_min_zoom || snapshot.cell_toggles.show_only_newborns)
		return;

	const bool no_curves = zoom < spring_curve_min_zoom; // optimization, if you cant see the curves, dont render them
	connection_renderer_.update(snapshot.render.tendon_connections, no_curves);
	connection_renderer_.draw(*m_window_);
}


// ─────────────────────────────────────────────────────────────────────────────
//  Selected-organism debug overlays
// ─────────────────────────────────────────────────────────────────────────────
void WorldRenderer::draw_protozoa_debug(const SimSnapshot& snapshot)
{
	if (!snapshot.protozoa_tracker.is_active || !snapshot.world_toggles.debug_mode)
		return;

	/* When the user has selected a protozoa we can draw more specific information on and around it */
	const ProtozoaTracker& protozoa = snapshot.protozoa_tracker;
	if (!protozoa.is_active)
		return;

	if (snapshot.cell_toggles.show_bounding_boxes)
		draw_protozoa_bounding_box(protozoa.bounds, *m_window_);

	draw_newborn_connection_radius(protozoa);
}

void WorldRenderer::draw_newborn_connection_radius(const ProtozoaTracker& protozoa)
{
	/* the radii at which newborn cells can connect */
	sf::CircleShape circle_outline;
	circle_outline.setPointCount(30);
	circle_outline.setFillColor({ 0, 0, 0, 0 });
	circle_outline.setOutlineColor({ 255, 255, 255, 100 });
	circle_outline.setOutlineThickness(10.f);

	// Index by position: cells[i] and bodies[i] are parallel arrays, so `i` must advance
	// for every cell, including the ones skipped below.
	for (int i = 0; i < protozoa.cell_count; ++i)
	{
		const Cell& cell = protozoa.cells[i];
		if (cell.internal_clock_ >= CellSettings::infant_time)
			continue;

		const sf::Vector2f pos = protozoa.bodies[i].get_pos();
		const float rad = cell.get < CellGenome::NewbornSearchRadius >();

		circle_outline.setRadius(rad);
		circle_outline.setPosition(pos - sf::Vector2f{ rad, rad });

		m_window_->draw(circle_outline);
	}
}