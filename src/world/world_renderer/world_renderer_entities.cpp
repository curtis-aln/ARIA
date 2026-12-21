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

	void glow_colors(const std::vector<sf::Color>& src, const RenderRange& r, const float gain, std::vector<sf::Color>& dst)
	{
		dst.resize(r.count);
		for (size_t i = 0; i < r.count; ++i)
		{
			const sf::Color c = src[r.first + i];
			dst[i] = { c.r, c.g, c.b, to_byte(static_cast<float>(c.a) * gain) };
		}
	}

	void rim_colors_from_inner(const std::vector<sf::Color>& src, const RenderRange& r, const float gain, const float whiten, std::vector<sf::Color>& dst)
	{
		const float w = std::clamp(whiten, 0.f, 1.f);
		const auto lift = [w](const std::uint8_t c) { return to_byte(static_cast<float>(c) + (255.f - static_cast<float>(c)) * w); };

		dst.resize(r.count);
		for (size_t i = 0; i < r.count; ++i)
		{
			const sf::Color c = src[r.first + i];
			dst[i] = { lift(c.r), lift(c.g), lift(c.b), to_byte(static_cast<float>(c.a) * gain) };
		}
	}

	void absorb_colors(const std::vector<sf::Color>& src, const RenderRange& r, const float strength, std::vector<sf::Color>& dst)
	{
		const auto take = [](const std::uint8_t c, const float k) { return to_byte((255.f - static_cast<float>(c)) * k); };

		dst.resize(r.count);
		for (size_t i = 0; i < r.count; ++i)
		{
			const sf::Color c = src[r.first + i];
			const float k = strength * static_cast<float>(c.a) * (1.f / 255.f);
			dst[i] = { take(c.r, k), take(c.g, k), take(c.b, k), 255 };
		}
	}

	void submit_batch(sf::RenderTarget& target, CircleBatchRenderer& renderer, const RenderRange& range,
		const std::vector<sf::Vector2f>& positions, const std::vector<float>& radii,
		const std::vector<CellDeformation>* deformations, const ContactFans* fans, const bool apply_interior_shift,
		const std::vector<uint32_t>* spin_ids)
	{
		renderer.set_slice(range.first, range.count);
		renderer.set_ids(spin_ids);
		renderer.set_positions(positions);
		renderer.set_radii(radii);
		renderer.set_deformations(deformations, apply_interior_shift);
		renderer.set_contact_fans(fans);
		renderer.update();
		renderer.render(target);
	}
}


// ─────────────────────────────────────────────────────────────────────────────
//  Protozoa
// ─────────────────────────────────────────────────────────────────────────────
void WorldRenderer::render_protozoa(const SimSnapshot& snapshot)
{
	using L = CellLookSettings;

	const auto& rd = snapshot.render;

	const size_t count = std::min({ rd.positions.size(), rd.velocities.size(), rd.radii.size(),
	rd.inner_colors.size(), rd.outer_colors.size() });

	const float zoom = snapshot.sim_stats.camera_zoom;

	assert(rd.velocities.size() == count && rd.radii.size() == count);
	assert(rd.inner_colors.size() == count && rd.outer_colors.size() == count);

	const SoftBodySolver::Input input{ rd.ids, rd.ages, rd.positions, rd.velocities, rd.radii,
	static_cast<uint64_t>(snapshot.world_stats.iterations_), zoom };
	const bool soft_bodies_on = SoftBodySettings::enabled && soft_body_solver_.build(input, cell_deformations_, contact_fans_);
	const std::vector<CellDeformation>* deformations = soft_bodies_on ? &cell_deformations_ : nullptr;
	const ContactFans* fans = (soft_bodies_on && contact_fans_.any) ? &contact_fans_ : nullptr;
	const float rim_slide_scale = SoftBodySettings::enabled ? SoftBodySettings::rim_slide_scale : 1.f;

	// the membrane is the outline: larger than the body, and slid opposite to the velocity so faster moving
// protozoa get a trailing edge. Built for every entity, each batch reads its own slice.
	const float outline_scale = CellManagerSettings::cell_outline_thickness;
	rim_radii_.resize(count);
	rim_positions_.resize(count);

	for (size_t i = 0; i < count; ++i)
	{
		const float base_radius = rd.radii[i];
		const float outer_radius = base_radius * outline_scale;
		const float margin = outer_radius - base_radius;

		const sf::Vector2f vel = rd.velocities[i];
		rim_positions_[i] = rd.positions[i] - rim_slide_scale * sf::Vector2f{ ease_out(margin, vel.x), ease_out(margin, vel.y) };
		rim_radii_[i] = outer_radius;
	}

	const auto slice = [count](const RenderRange r)
		{
			const uint32_t first = static_cast<uint32_t>(std::min<size_t>(r.first, count));
			return RenderRange{ first, static_cast<uint32_t>(std::min<size_t>(r.count, count - first)) };
		};

	struct Layer
	{
		SpeciesBatches& batches;
		RenderRange range;
		const SpeciesLook& look;
		const std::vector<uint32_t>* spin_ids;   // matter is spun by id so the blobs don't look stamped
	};
	const Layer layers[] = {
		{ cell_batches_,   slice(rd.cell_range),   L::cells,  nullptr },
		{ matter_batches_, slice(rd.matter_range), L::matter, &rd.ids },
		{ food_batches_,   slice(rd.food_range),   L::food,   nullptr } };

	// Passes stay grouped (all absorb, then all body, then all rim): absorb multiplies, the others add, and
	// each kind of blend is order independent within its pass.
	if (zoom >= body_min_zoom)   // sub-pixel cells when zoomed far out: skip absorption and interior glow
	{
		for (const Layer& l : layers)
		{
			const float strength = L::absorb * l.look.absorb;
			if (l.range.count == 0 || strength <= 0.f)
				continue;
			absorb_colors(rd.inner_colors, l.range, strength, l.batches.absorb.color_buffer());
			submit_batch(*m_target_, l.batches.absorb, l.range, rd.positions, rd.radii, deformations, fans, true, l.spin_ids);
		}

		for (const Layer& l : layers)
		{
			if (l.range.count == 0)
				continue;
			glow_colors(rd.inner_colors, l.range, L::body_glow * l.look.body_glow, l.batches.body.color_buffer());
			submit_batch(*m_target_, l.batches.body, l.range, rd.positions, rd.radii, deformations, fans, true, l.spin_ids);
		}
	}

	for (const Layer& l : layers)
	{
		if (l.range.count == 0)
			continue;

		const float gain = L::rim_glow * l.look.rim_glow;
		if (L::rim_uses_outer)
			glow_colors(rd.outer_colors, l.range, gain, l.batches.rim.color_buffer());
		else
			rim_colors_from_inner(rd.inner_colors, l.range, gain, L::rim_whiten * l.look.rim_whiten, l.batches.rim.color_buffer());

		submit_batch(*m_target_, l.batches.rim, l.range, rim_positions_, rim_radii_, deformations, fans, false, l.spin_ids);
	}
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

	connection_renderer_.update(snapshot.render.tendon_connections);
	connection_renderer_.draw(*m_target_);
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
		draw_protozoa_bounding_box(protozoa.bounds, *m_target_);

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

		m_target_->draw(circle_outline);
	}
}