#include "depth_backdrop.h"

#include <SFML/Graphics/Color.hpp>
#include <SFML/Graphics/RenderStates.hpp>
#include <SFML/Graphics/RenderTarget.hpp>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <simulation/settings/settings.h>

#include "backdrop_atlas.h"
#include "backdrop_emit.h"
#include "backdrop_flow.h"
#include "backdrop_lens_dirt.h"
#include "backdrop_palette.h"
#include "backdrop_settings.h"
#include "../lens/lens_settings.h"

namespace
{
	constexpr std::size_t k_verts_per_quad = backdrop::k_verts_per_quad;
	// A sprite can be two quads (sharp and soft, cross-fading), so the quad caps are doubled to keep the sprite capacity.
	constexpr std::size_t k_max_back_quads = 20480;
	constexpr std::size_t k_max_dark_quads = 5120;
	constexpr std::size_t k_max_front_quads = 2560;
	constexpr std::size_t k_lens_dirt_quads = 128;   // reserve for the dust

	constexpr float k_fallback_focus_depth = backdrop::k_world_depth;

	// Light blockers: dst.rgb *= 1 - src.a. Colourless, and the shape comes from the atlas alpha.
	const sf::BlendMode k_blend_absorb(sf::BlendMode::Factor::Zero, sf::BlendMode::Factor::OneMinusSrcAlpha, sf::BlendMode::Equation::Add,
		sf::BlendMode::Factor::Zero, sf::BlendMode::Factor::One, sf::BlendMode::Equation::Add);

	// dst.rgb *= src.rgb, destination alpha untouched
	const sf::BlendMode k_blend_multiply(sf::BlendMode::Factor::DstColor, sf::BlendMode::Factor::Zero, sf::BlendMode::Equation::Add,
		sf::BlendMode::Factor::Zero, sf::BlendMode::Factor::One, sf::BlendMode::Equation::Add);

	// Drift is stored in layer units (pixels / scale), so a zoom change never moves the content.
	void advance_drift(std::array<sf::Vector2<double>, k_backdrop_total_layers>& offsets, const double time, const float zoom, const float step)
	{
		if (step <= 0.f)
			return;

		for (int i = 0; i < k_backdrop_total_layers; ++i)
		{
			const BackdropLayer& layer = backdrop_layer_at(i);
			const double scale = backdrop::layer_scale(zoom, layer.depth, BackdropSettings::parallax);
			offsets[i] += backdrop::drift_px_per_s(layer, i, time, BackdropSettings::flow_shear)
				* (static_cast<double>(BackdropSettings::drift_speed) * step / scale);
		}
	}

	// Multiplies the pale palette tints by the imaging method's backdrop tint (dark field, phase contrast, ...).
	backdrop::Palette apply_imaging_tint(backdrop::Palette palette, const ImagingStyle& style)
	{
		if (!style.backdrop_tint_active)
			return palette;

		const auto mul = [&](const sf::Color c)
			{
				const auto channel = [](const std::uint8_t v, const float k) { return static_cast<std::uint8_t>(std::clamp(v * k, 0.f, 255.f) + 0.5f); };
				return sf::Color(channel(c.r, style.backdrop_tint.r), channel(c.g, style.backdrop_tint.g), channel(c.b, style.backdrop_tint.b), c.a);
			};
		for (sf::Color& t : palette.tint)
			t = mul(t);
		palette.fog = mul(palette.fog);
		return palette;
	}

	backdrop::Frame make_frame(const sf::Vector2u target_size, const sf::Vector2f pivot, const sf::Vector2f camera_center, const float zoom,
		const double time, const float focus_depth, const ImagingStyle& style, const backdrop::Palette& palette, const float rotation_degrees)
	{
		using S = BackdropSettings;
		using L = LensSettings;

		return backdrop::Frame{
			.center = { camera_center.x, camera_center.y },
			.half_window = sf::Vector2f(target_size) * 0.5f,
			.pivot = pivot,
			.zoom = zoom,
			.intensity = S::intensity * style.backdrop_gain,
			.density = S::density,
			.parallax = S::parallax,
			.time = time,
			.palette = palette,
			.dof = L::enabled && L::depth_of_field,
			.focus_depth = (std::isfinite(focus_depth) && focus_depth > 0.f) ? focus_depth : k_fallback_focus_depth,
			.dof_width = std::max(L::dof_width, 0.05f),
			.bokeh_growth = std::max(L::bokeh_growth, 0.f),
			.patchiness = std::clamp(S::patchiness, 0.f, 1.f),
			.patch_scale = std::max(S::patch_scale, 1.f),
			.jitter = std::max(S::jitter, 0.f),
			.swirl = std::max(S::flow_swirl, 0.f),
			.flow_shear = std::max(S::flow_shear, 0.f),
			.dark_objects = std::clamp(S::dark_objects, 0.f, 1.f),
			.align_to_flow = S::align_to_flow,
			.rotation = static_cast<double>(rotation_degrees) * 3.14159265358979323846 / 180.0
		};
	}
}


bool DepthBackdrop::init()
{
	m_back_.reserve(k_max_back_quads * k_verts_per_quad);
	m_dark_.reserve(k_max_dark_quads * k_verts_per_quad);
	m_front_.reserve(k_max_front_quads * k_verts_per_quad);
	m_lens_.reserve(k_lens_dirt_quads * k_verts_per_quad);
	m_ready_ = build_backdrop_atlas(m_atlas_);
	return m_ready_;
}

void DepthBackdrop::update(const sf::Vector2u window_size, const sf::Vector2u target_size, const sf::Vector2f pivot,
	const sf::Vector2f camera_center, const float zoom, const float dt,
	const float focus_depth, const ImagingStyle& style, const float rotation_degrees)
{
	using S = BackdropSettings;

	m_back_.clear();
	m_dark_.clear();
	m_front_.clear();
	m_lens_.clear();
	m_vignette_.clear();
	if (!m_ready_ || window_size.x == 0 || window_size.y == 0 || target_size.x == 0 || target_size.y == 0 || !std::isfinite(zoom) || zoom <= 0.f)
		return;

	m_pixel_view_ = sf::View(sf::FloatRect({ 0.f, 0.f }, sf::Vector2f(target_size)));
	m_window_view_ = sf::View(sf::FloatRect({ 0.f, 0.f }, sf::Vector2f(window_size)));

	const float step = S::animate ? std::min(dt, 0.1f) : 0.f;
	m_time_ += step;

	const backdrop::Palette palette = apply_imaging_tint(backdrop::make_palette(m_time_), style);

	if (S::enabled)
	{
		const backdrop::Frame frame = make_frame(target_size, pivot, camera_center, zoom, m_time_, focus_depth, style, palette, rotation_degrees);
		advance_drift(m_offsets_, m_time_, zoom, step);

		backdrop::Batch back{ m_back_, k_max_back_quads * k_verts_per_quad, &m_dark_, k_max_dark_quads * k_verts_per_quad };
		for (int i = 0; i < k_backdrop_layer_count; ++i)
			backdrop::emit_layer(back, frame, k_backdrop_layers[i], i, m_offsets_[i]);

		if (S::foreground)
		{
			backdrop::Batch front{ m_front_, k_max_front_quads * k_verts_per_quad };
			backdrop::emit_layer(front, frame, k_backdrop_foreground, k_backdrop_layer_count, m_offsets_[k_backdrop_layer_count]);
		}
	}

	// the instrument is independent of the sample: dust and vignette stay even with the particles off
	const sf::Vector2f window(window_size);
	backdrop::emit_lens_dirt(m_lens_, window, palette, std::max(S::lens_dirt, 0.f) * style.backdrop_gain);
	backdrop::build_vignette(m_vignette_, window, std::clamp(S::vignette, 0.f, 1.f));
}

void DepthBackdrop::draw_back(sf::RenderTarget& target) const
{
	draw_batch(target, m_back_, m_pixel_view_, sf::BlendAdd, &m_atlas_);
	draw_batch(target, m_dark_, m_pixel_view_, k_blend_absorb, &m_atlas_);
}

void DepthBackdrop::draw_front(sf::RenderTarget& target) const
{
	draw_batch(target, m_front_, m_pixel_view_, sf::BlendAdd, &m_atlas_);
}

void DepthBackdrop::draw_lens(sf::RenderTarget& target) const
{
	draw_batch(target, m_lens_, m_window_view_, sf::BlendAdd, &m_atlas_);
	draw_batch(target, m_vignette_, m_window_view_, k_blend_multiply, nullptr);
}

// Sprites are positioned in pixels, so they are drawn with a plain pixel view and the camera view is restored after.
void DepthBackdrop::draw_batch(sf::RenderTarget& target, const std::vector<sf::Vertex>& verts, const sf::View& view,
	const sf::BlendMode& blend, const sf::Texture* texture) const
{
	if (verts.empty())
		return;

	const sf::View saved = target.getView();
	target.setView(view);

	sf::RenderStates states;
	states.blendMode = blend;
	states.texture = texture;
	target.draw(verts.data(), verts.size(), sf::PrimitiveType::Triangles, states);

	target.setView(saved);
}