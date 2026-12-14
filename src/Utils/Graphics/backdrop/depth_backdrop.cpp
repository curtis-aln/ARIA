#include "depth_backdrop.h"

#include <SFML/Graphics/Color.hpp>
#include <SFML/Graphics/RenderStates.hpp>
#include <SFML/Graphics/RenderTarget.hpp>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <imgui.h>
#include <simulation/settings/settings.h>

#include "backdrop_hash.h"
#include "../microscope/lens_focus.h"
#include "../microscope/lens_fx.h"

namespace
{
	constexpr float       k_two_pi = 6.2831853f;
	constexpr std::size_t k_verts_per_quad = 6;
	// A sprite can now be two quads (sharp and soft, cross-fading), so the quad caps are doubled to keep
	// the same sprite capacity as before.
	constexpr std::size_t k_max_back_quads = 8192;
	constexpr std::size_t k_max_front_quads = 1024;

	constexpr float k_min_size_px = 1.5f;        // smaller sprites are culled
	constexpr float k_full_alpha_size_px = 5.f;  // below this they fade out so they don't shimmer
	constexpr float k_fallback_hue = 185.f;      // when the preset has no usable colour (Void Black)

	constexpr float k_world_depth = 1.f;         // depth of the world plane, where the lens rests
	constexpr float k_min_weight = 0.02f;        // a cross-fade quad lighter than this is not worth drawing


	using Offsets = std::array<sf::Vector2<double>, k_backdrop_total_layers>;

	struct Palette
	{
		std::array<sf::Color, 3> tint; // cool, analogous, warm
		sf::Color                fog;  // the preset's own hue at full brightness
	};

	struct Frame
	{
		sf::Vector2<double> center;      // camera centre in world units
		sf::Vector2f        half_window; // pixels
		float               zoom;
		float               intensity;
		float               density;
		float               parallax;
		double              time;
		Palette             palette;
		bool                dof;           // depth of field on
		float               focus_depth;   // depth the lens is focused at; 1 = the world plane
		float               dof_width;
		float               bokeh_growth;
	};

	struct LayerCtx
	{
		const BackdropLayer& layer;
		int                      index;
		double                   scale;  // pixels per layer unit
		sf::Vector2<double>      center; // layer-space point under the screen centre (camera minus drift)
		std::array<sf::Color, 3> tint;
		float                    soft_chance; // chance a sprite is soft, after the focus has been applied
		float                    growth;      // size multiplier from defocus, 1 = unchanged
	};

	struct TileCtx
	{
		double size_layer; // tile size in layer units
		double size_px;    // tile size on screen
		int    octave;
		float  weight;     // cross-fade weight of this octave
		float  p_present;
	};

	struct Batch
	{
		std::vector<sf::Vertex>& verts;
		std::size_t              max_verts;
	};

	struct Instance
	{
		sf::Vector2f screen;
		float        size_px;
		float        angle;
		int          shape;
		int          softness;
	};


	// ── colour ───────────────────────────────────────────────────────────────
	struct Hsv { float h, s, v; };

	Hsv to_hsv(const sf::Color c)
	{
		const float r = static_cast<float>(c.r) / 255.f;
		const float g = static_cast<float>(c.g) / 255.f;
		const float b = static_cast<float>(c.b) / 255.f;
		const float mx = std::max({ r, g, b });
		const float d = mx - std::min({ r, g, b });

		float h = 0.f;
		if (d > 1e-6f)
		{
			if (mx == r)      h = std::fmod((g - b) / d, 6.f);
			else if (mx == g) h = (b - r) / d + 2.f;
			else              h = (r - g) / d + 4.f;
			h *= 60.f;
			if (h < 0.f)
				h += 360.f;
		}
		return { h, mx > 0.f ? d / mx : 0.f, mx };
	}

	sf::Color from_hsv(float h, const float s, const float v)
	{
		h = std::fmod(h, 360.f);
		if (h < 0.f)
			h += 360.f;

		const float c = v * s;
		const float x = c * (1.f - std::abs(std::fmod(h / 60.f, 2.f) - 1.f));
		const float m = v - c;
		const int   sector = static_cast<int>(h / 60.f) % 6;

		const float r[6] = { c, x, 0.f, 0.f, x, c };
		const float g[6] = { x, c, c, x, 0.f, 0.f };
		const float b[6] = { 0.f, 0.f, x, c, c, x };

		const auto byte = [](const float f) { return static_cast<std::uint8_t>(std::clamp(f * 255.f + 0.5f, 0.f, 255.f)); };
		return sf::Color(byte(r[sector] + m), byte(g[sector] + m), byte(b[sector] + m));
	}

	sf::Color lerp_color(const sf::Color a, const sf::Color b, const float t)
	{
		const auto ch = [t](const std::uint8_t x, const std::uint8_t y)
			{
				return static_cast<std::uint8_t>(static_cast<float>(x) + (static_cast<float>(y) - static_cast<float>(x)) * t + 0.5f);
			};
		return sf::Color(ch(a.r, b.r), ch(a.g, b.g), ch(a.b, b.b));
	}

	// Pale, low saturation tints so nothing competes with the saturated food and cells. The hue follows
	// the active background preset and wanders a few degrees over minutes ("tide").
	Palette make_palette(const double t)
	{
		const auto& presets = SimulationSettings::bg_presets;
		const int idx = std::clamp(SimulationSettings::bg_preset_index, 0, static_cast<int>(presets.size()) - 1);
		const std::vector<sf::Color>& stops = presets[idx].colors;
		const sf::Color accent = stops.size() > 1 ? stops[1] : SimulationSettings::window_color;

		Hsv hsv = to_hsv(accent);
		if (hsv.s < 0.12f || hsv.v < 0.08f)
			hsv = { k_fallback_hue, 0.6f, 0.4f };

		const float tide = static_cast<float>(14.0 * std::sin(t * 0.021) + 8.0 * std::sin(t * 0.0067 + 1.3));
		const float hue = hsv.h + tide;

		return Palette{ { from_hsv(hue, 0.36f, 1.f), from_hsv(hue + 38.f, 0.32f, 1.f), from_hsv(38.f + tide * 0.3f, 0.50f, 1.f) },
						from_hsv(hue, 0.75f, 1.f) };
	}

	std::array<sf::Color, 3> make_tints(const Palette& p, const float fog)
	{
		return { lerp_color(p.tint[0], p.fog, fog), lerp_color(p.tint[1], p.fog, fog), lerp_color(p.tint[2], p.fog, fog) };
	}


	// ── layers ───────────────────────────────────────────────────────────────
	const BackdropLayer& layer_at(const int i)
	{
		return i < k_backdrop_layer_count ? k_backdrop_layers[i] : k_backdrop_foreground;
	}

	// pixels per layer unit
	double layer_scale(const float zoom, const float depth, const float parallax)
	{
		return static_cast<double>(zoom) * std::max(0.02f, 1.f + (depth - 1.f) * parallax);
	}

	// One slowly wandering current shared by every layer, with a little per-layer variation.
	sf::Vector2<double> drift_px_per_s(const BackdropLayer& layer, const int index, const double t)
	{
		const double angle = 0.6 + 0.9 * std::sin(t * 0.017) + 0.35 * std::sin(t * 0.05 + 2.0 * index);
		return { std::cos(angle) * layer.drift_px, std::sin(angle) * layer.drift_px };
	}

	// Drift is stored in layer units (pixels / scale), so a zoom change never moves the content.
	void advance_drift(Offsets& offsets, const Frame& f, const float step)
	{
		if (step <= 0.f)
			return;

		for (int i = 0; i < k_backdrop_total_layers; ++i)
		{
			const BackdropLayer& layer = layer_at(i);
			const double scale = layer_scale(f.zoom, layer.depth, f.parallax);
			offsets[i] += drift_px_per_s(layer, i, f.time) * (static_cast<double>(BackdropSettings::drift_speed) * step / scale);
		}
	}


	// ── geometry ─────────────────────────────────────────────────────────────
	int pick_shape(const std::array<float, k_backdrop_shape_count>& weights, float r)
	{
		float total = 0.f;
		for (const float w : weights)
			total += w;

		r *= total;
		for (int i = 0; i < k_backdrop_shape_count; ++i)
		{
			if (r < weights[i])
				return i;
			r -= weights[i];
		}
		return k_backdrop_shape_count - 1;
	}

	void push_quad(std::vector<sf::Vertex>& out, const Instance& in, const sf::Color color)
	{
		const sf::FloatRect uv = backdrop_atlas_rect(in.shape, in.softness);
		const float h = in.size_px * 0.5f;
		const sf::Vector2f ax{ std::cos(in.angle) * h, std::sin(in.angle) * h };
		const sf::Vector2f ay{ -ax.y, ax.x };

		const sf::Vector2f p00 = in.screen - ax - ay;
		const sf::Vector2f p10 = in.screen + ax - ay;
		const sf::Vector2f p11 = in.screen + ax + ay;
		const sf::Vector2f p01 = in.screen - ax + ay;

		const sf::Vector2f t00 = uv.position;
		const sf::Vector2f t10{ uv.position.x + uv.size.x, uv.position.y };
		const sf::Vector2f t11 = uv.position + uv.size;
		const sf::Vector2f t01{ uv.position.x, uv.position.y + uv.size.y };

		out.push_back({ .position = p00, .color = color, .texCoords = t00 });
		out.push_back({ .position = p10, .color = color, .texCoords = t10 });
		out.push_back({ .position = p11, .color = color, .texCoords = t11 });
		out.push_back({ .position = p00, .color = color, .texCoords = t00 });
		out.push_back({ .position = p11, .color = color, .texCoords = t11 });
		out.push_back({ .position = p01, .color = color, .texCoords = t01 });
	}

	// Returns false once the batch is full.
	bool emit_slot(Batch& out, const Frame& f, const LayerCtx& ctx, const TileCtx& tile,
		const std::int64_t tx, const std::int64_t ty, const int slot)
	{
		if (out.verts.size() + 2 * k_verts_per_quad > out.max_verts) // room for a sharp and a soft quad
			return false;

		const BackdropLayer& layer = ctx.layer;
		BackdropRng rng(backdrop_hash::tile_seed(tx, ty, ctx.index, tile.octave, slot));
		if (rng.next() >= tile.p_present)
			return true;

		const float jitter_x = rng.range(0.1f, 0.9f);
		const float jitter_y = rng.range(0.1f, 0.9f);
		const int   shape = pick_shape(layer.shape_weight, rng.next());
		const float size_roll = rng.next();
		const float size_frac = layer.size_min + (layer.size_max - layer.size_min) * size_roll * size_roll; // favour small
		const float base_alpha = rng.range(0.35f, 1.f);
		const float soft_roll = rng.next(); // same draw as before, so every other value in the stream is unchanged
		const float tint_roll = rng.next();
		const float wander_phase_x = rng.range(0.f, k_two_pi);
		const float wander_phase_y = rng.range(0.f, k_two_pi);
		const float wander_rate_x = rng.range(0.07f, 0.30f);
		const float wander_rate_y = rng.range(0.07f, 0.30f);
		const float breathe_phase = rng.range(0.f, k_two_pi);
		const float breathe_rate = rng.range(0.05f, 0.25f);
		const float angle0 = rng.range(0.f, k_two_pi);
		const float spin = rng.range(-0.05f, 0.05f);

		const double wander_x = layer.wobble * std::sin(f.time * wander_rate_x + wander_phase_x);
		const double wander_y = layer.wobble * std::sin(f.time * wander_rate_y + wander_phase_y);
		const double lx = (static_cast<double>(tx) + jitter_x + wander_x) * tile.size_layer;
		const double ly = (static_cast<double>(ty) + jitter_y + wander_y) * tile.size_layer;

		Instance in;
		in.screen = { static_cast<float>((lx - ctx.center.x) * ctx.scale) + f.half_window.x,
					  static_cast<float>((ly - ctx.center.y) * ctx.scale) + f.half_window.y };
		in.size_px = size_frac * static_cast<float>(tile.size_px) * ctx.growth;
		in.angle = angle0 + spin * static_cast<float>(f.time);
		in.shape = shape;
		in.softness = 0;

		if (in.size_px < k_min_size_px)
			return true;

		const float reach = in.size_px * 0.72f; // half diagonal, covers any rotation
		if (in.screen.x < -reach || in.screen.x > 2.f * f.half_window.x + reach ||
			in.screen.y < -reach || in.screen.y > 2.f * f.half_window.y + reach)
			return true;

		const float size_fade = std::min(in.size_px / k_full_alpha_size_px, 1.f);
		const float breathe = 0.7f + 0.3f * static_cast<float>(std::sin(f.time * breathe_rate + breathe_phase));
		// A bigger sprite is spread over more area, so divide by the area gain: out of focus highlights
		// get bigger and fainter, and the total light stays the same. growth = 1 changes nothing.
		const float alpha = layer.alpha * f.intensity * tile.weight * base_alpha * size_fade * breathe / (ctx.growth * ctx.growth);

		// How soft this sprite is. With depth of field off this is the old hard test, so the result is
		// exactly the old single quad. With it on, the same test becomes a cross-fade (see soft_weight).
		const float soft_weight = f.dof ? lens_focus::soft_weight(soft_roll, ctx.soft_chance)
			: (soft_roll < layer.soft_chance ? 1.f : 0.f);

		sf::Color color = ctx.tint[tint_roll < 0.62f ? 0 : (tint_roll < 0.88f ? 1 : 2)];
		const auto emit_variant = [&](const int softness, const float weight)
			{
				if (weight < k_min_weight)
					return;

				const auto alpha_byte = static_cast<std::uint8_t>(std::clamp(alpha * weight, 0.f, 1.f) * 255.f + 0.5f);
				if (alpha_byte == 0)
					return;

				color.a = alpha_byte;
				in.softness = softness;
				push_quad(out.verts, in, color);
			};
		emit_variant(0, 1.f - soft_weight);
		emit_variant(1, soft_weight);
		return true;
	}

	void emit_octave(Batch& out, const Frame& f, const LayerCtx& ctx, const int octave, const float weight)
	{
		if (weight < 0.01f)
			return;

		const BackdropLayer& layer = ctx.layer;
		const double size_layer = std::ldexp(1.0, octave);
		const TileCtx tile{ size_layer, size_layer * ctx.scale, octave, weight,
							std::clamp(layer.occupancy * f.density, 0.f, 1.f) };

		const double half_w = f.half_window.x / ctx.scale;
		const double half_h = f.half_window.y / ctx.scale;
		// Sprites overhang their tile, and defocused ones overhang more.
		const int    pad = static_cast<int>(std::ceil(layer.size_max * 0.5f * ctx.growth + layer.wobble));

		const auto first = [&](const double c, const double half) { return static_cast<std::int64_t>(std::floor((c - half) / size_layer)) - pad; };
		const auto last = [&](const double c, const double half) { return static_cast<std::int64_t>(std::floor((c + half) / size_layer)) + pad; };

		const std::int64_t ty1 = last(ctx.center.y, half_h);
		const std::int64_t tx1 = last(ctx.center.x, half_w);

		for (std::int64_t ty = first(ctx.center.y, half_h); ty <= ty1; ++ty)
			for (std::int64_t tx = first(ctx.center.x, half_w); tx <= tx1; ++tx)
				for (int slot = 0; slot < layer.per_tile; ++slot)
					if (!emit_slot(out, f, ctx, tile, tx, ty, slot))
						return;
	}

	void emit_layer(Batch& out, const Frame& f, const BackdropLayer& layer, const int index, const sf::Vector2<double>& offset)
	{
		const double scale = layer_scale(f.zoom, layer.depth, f.parallax);

		// Pick the two tile octaves whose on-screen size brackets target_px, and cross-fade them.
		const double e = std::log2(static_cast<double>(layer.target_px) / scale);
		const int    k0 = static_cast<int>(std::floor(e));
		const float  t = static_cast<float>(e - k0);
		const float  s = t * t * (3.f - 2.f * t);

		// Depth of field. Everything is measured against where the lens rests (the world plane), so with
		// no focus change a layer looks exactly as designed; moving the focus then pulls layers softer or
		// sharper from there. Raw layer depth is used (not the parallax-scaled one) so the look does not
		// change when the parallax slider is moved.
		float soft_chance = layer.soft_chance;
		float growth = 1.f;
		if (f.dof)
		{
			// Unclamped shift in log-depth distance from the focus plane, relative to rest. Unlike the
			// clamped coc difference, layers that are already fully soft at rest can still respond.
			const float ld = std::log(layer.depth);
			const float shift = (std::fabs(ld - std::log(f.focus_depth)) - std::fabs(ld - std::log(k_world_depth))) / f.dof_width;

			soft_chance = std::clamp(layer.soft_chance + shift, 0.f, 1.f);
			growth = std::min(1.f + f.bokeh_growth * std::max(shift, 0.f), 3.f);   // cap: alpha is divided by growth^2
		}

		const LayerCtx ctx{ .layer = layer, .index = index, .scale = scale,
							.center = { f.center.x - offset.x, f.center.y - offset.y },
							.tint = make_tints(f.palette, layer.fog),
							.soft_chance = soft_chance, .growth = growth };

		emit_octave(out, f, ctx, k0, 1.f - s);
		emit_octave(out, f, ctx, k0 + 1, s);
	}
}


bool DepthBackdrop::init()
{
	m_back_.reserve(k_max_back_quads * k_verts_per_quad);
	m_front_.reserve(k_max_front_quads * k_verts_per_quad);
	m_ready_ = build_backdrop_atlas(m_atlas_);
	return m_ready_;
}

void DepthBackdrop::update(const sf::Vector2u window_size, const sf::Vector2f camera_center, const float zoom, const float dt,
	const float focus_depth, const ImagingStyle& style)
{
	using S = BackdropSettings;
	using L = LensSettings;

	m_back_.clear();
	m_front_.clear();
	if (!m_ready_ || !S::enabled || window_size.x == 0 || window_size.y == 0 || !std::isfinite(zoom) || zoom <= 0.f)
		return;

	const float step = S::animate ? std::min(dt, 0.1f) : 0.f;
	m_time_ += step;

	Palette palette = make_palette(m_time_);
	if (style.backdrop_tint_active)
	{
		const auto mul = [&](const sf::Color c)
			{
				const auto ch = [](const std::uint8_t v, const float k) { return static_cast<std::uint8_t>(std::clamp(v * k, 0.f, 255.f) + 0.5f); };
				return sf::Color(ch(c.r, style.backdrop_tint.r), ch(c.g, style.backdrop_tint.g), ch(c.b, style.backdrop_tint.b), c.a);
			};
		for (sf::Color& t : palette.tint)
			t = mul(t);
		palette.fog = mul(palette.fog);
	}

	const Frame frame{
		.center = { camera_center.x, camera_center.y },
		.half_window = sf::Vector2f(window_size) * 0.5f,
		.zoom = zoom,
		.intensity = S::intensity * style.backdrop_gain,
		.density = S::density,
		.parallax = S::parallax,
		.time = m_time_,
		.palette = palette,
		.dof = L::enabled && L::depth_of_field,
		.focus_depth = (std::isfinite(focus_depth) && focus_depth > 0.f) ? focus_depth : k_world_depth,
		.dof_width = std::max(L::dof_width, 0.05f),
		.bokeh_growth = std::max(L::bokeh_growth, 0.f) };

	advance_drift(m_offsets_, frame, step);

	Batch back{ m_back_, k_max_back_quads * k_verts_per_quad };
	for (int i = 0; i < k_backdrop_layer_count; ++i)
		emit_layer(back, frame, k_backdrop_layers[i], i, m_offsets_[i]);

	if (S::foreground)
	{
		Batch front{ m_front_, k_max_front_quads * k_verts_per_quad };
		emit_layer(front, frame, k_backdrop_foreground, k_backdrop_layer_count, m_offsets_[k_backdrop_layer_count]);
	}

	m_pixel_view_ = sf::View(sf::FloatRect({ 0.f, 0.f }, sf::Vector2f(window_size)));
}

void DepthBackdrop::draw_back(sf::RenderTarget& target) const { draw_batch(target, m_back_); }
void DepthBackdrop::draw_front(sf::RenderTarget& target) const { draw_batch(target, m_front_); }

// Sprites are positioned in pixels, so they are drawn with a plain pixel view and the camera view is restored after.
void DepthBackdrop::draw_batch(sf::RenderTarget& target, const std::vector<sf::Vertex>& verts) const
{
	if (verts.empty())
		return;

	const sf::View saved = target.getView();
	target.setView(m_pixel_view_);

	sf::RenderStates states;
	states.blendMode = sf::BlendAdd;
	states.texture = &m_atlas_;
	target.draw(verts.data(), verts.size(), sf::PrimitiveType::Triangles, states);

	target.setView(saved);
}


void draw_backdrop_ui()
{
	using S = BackdropSettings;
	ImGui::SeparatorText("Depth backdrop");

	ImGui::Checkbox("Enabled##backdrop", &S::enabled);
	ImGui::SetItemTooltip("Parallax layers of drifting microscopic debris behind the world.");

	ImGui::BeginDisabled(!S::enabled);
	ImGui::Checkbox("Foreground##backdrop", &S::foreground);
	ImGui::SetItemTooltip("Very faint, out of focus particles that pass in front of the world.");
	ImGui::SameLine();
	ImGui::Checkbox("Animate##backdrop", &S::animate);
	ImGui::SetItemTooltip("Drift, wander, breathing and the slow colour tide. Off freezes the backdrop.");

	ImGui::SetNextItemWidth(-1.f);
	ImGui::SliderFloat("##backdrop_intensity", &S::intensity, 0.f, 2.5f, "Intensity %.2f");
	ImGui::SetNextItemWidth(-1.f);
	ImGui::SliderFloat("##backdrop_density", &S::density, 0.25f, 2.f, "Density %.2f");
	ImGui::SetNextItemWidth(-1.f);
	ImGui::SliderFloat("##backdrop_drift", &S::drift_speed, 0.f, 3.f, "Drift speed %.2f");
	ImGui::SetNextItemWidth(-1.f);
	ImGui::SliderFloat("##backdrop_parallax", &S::parallax, 0.f, 1.2f, "Parallax %.2f");
	ImGui::SetItemTooltip("How much slower the far layers pan than the world. 0 makes the backdrop flat.");
	ImGui::EndDisabled();
}