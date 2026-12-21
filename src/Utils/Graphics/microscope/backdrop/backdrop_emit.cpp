#include "backdrop_emit.h"

#include <algorithm>
#include <cmath>

#include "backdrop_atlas.h"
#include "backdrop_flow.h"
#include "backdrop_hash.h"
#include "backdrop_noise.h"
#include "../lens/lens_focus.h"

namespace
{
	constexpr float k_two_pi = 6.2831853f;

	constexpr float k_min_size_px = 1.5f;        // smaller sprites are culled
	constexpr float k_full_alpha_size_px = 5.f;  // below this they fade out so they don't shimmer
	constexpr float k_min_weight = 0.02f;        // a cross-fade quad lighter than this is not worth drawing

	// Brownian jitter: amplitude in pixels at jitter = 1 for a tiny sprite, falling off for bigger ones.
	constexpr float k_jitter_px = 3.f;
	constexpr float k_jitter_size_ref_px = 10.f;
	constexpr float k_swirl_tiles = 0.35f;       // peak displacement of the swirl, in tiles, at flow_swirl = 1

	// Light blockers: chance that a sprite of each shape (Speck, Disc, Ring, Ghost, Wisp) darkens instead of glowing
	constexpr std::array<float, k_backdrop_shape_count> k_dark_chance{ 0.35f, 0.25f, 0.f, 0.30f, 0.15f };
	constexpr float k_dark_gain = 0.8f;
	constexpr float k_dark_max_alpha = 0.55f;
	constexpr int   k_first_dark_layer = 1;      // the haze layer stays a glow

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

	// Four small incommensurate sines per axis: reads as random shaking at a few hertz, with no state.
	sf::Vector2f brownian_offset(const double t, const float phase_x, const float phase_y, const float rate_a, const float rate_b, const float amplitude)
	{
		const double a = t * rate_a, b = t * rate_b;
		const float x = static_cast<float>(std::sin(a + phase_x) + 0.6 * std::sin(b + phase_y) + 0.4 * std::sin((a + b) * 0.73 + phase_x + phase_y));
		const float y = static_cast<float>(std::cos(b * 1.1 + phase_y) + 0.6 * std::sin(a * 0.9 + phase_x + 1.3) + 0.4 * std::sin((a - b) * 1.17 + phase_y));
		return { x * amplitude * 0.5f, y * amplitude * 0.5f };
	}
}

namespace backdrop
{
	double layer_scale(const float zoom, const float depth, const float parallax)
	{
		return static_cast<double>(zoom) * std::max(0.02f, 1.f + (depth - 1.f) * parallax);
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

		// patches and voids scale the chance; the draw itself is always taken so the stream is unchanged
		const float present_roll = rng.next();
		float p_present = tile.p_present;
		if (f.patchiness > 0.f)
			p_present = std::clamp(p_present * patch_factor(tx, ty, ctx.index, tile.octave, f.patch_scale, f.patchiness), 0.f, 1.f);
		if (present_roll >= p_present)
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

		// new draws go after the old ones, so every sprite keeps its old look when the new effects are off
		const float dark_roll = rng.next();
		const float shake_phase_x = rng.range(0.f, k_two_pi);
		const float shake_phase_y = rng.range(0.f, k_two_pi);
		const float shake_rate_a = rng.range(12.f, 56.f);   // rad/s, about 2 to 9 Hz
		const float shake_rate_b = rng.range(12.f, 56.f);

		const double wander_x = layer.wobble * std::sin(f.time * wander_rate_x + wander_phase_x);
		const double wander_y = layer.wobble * std::sin(f.time * wander_rate_y + wander_phase_y);

		// currents: a smooth field over tile space, so neighbours are carried the same way
		double swirl_x = 0.0, swirl_y = 0.0;
		if (f.swirl > 0.f)
		{
			const double u = static_cast<double>(tx) + jitter_x, v = static_cast<double>(ty) + jitter_y;
			const double amp = static_cast<double>(f.swirl) * k_swirl_tiles;
			swirl_x = amp * std::sin(0.45 * v + 0.11 * f.time + ctx.index * 1.3);
			swirl_y = amp * std::sin(0.45 * u + 0.13 * f.time + ctx.index * 2.1 + 1.0);
		}

		const double lx = (static_cast<double>(tx) + jitter_x + wander_x + swirl_x) * tile.size_layer;
		const double ly = (static_cast<double>(ty) + jitter_y + wander_y + swirl_y) * tile.size_layer;

		Instance in;
		in.screen = ctx.view.to_screen(lx, ly);

		in.size_px = size_frac * static_cast<float>(tile.size_px) * ctx.growth;
		in.angle = angle0 + spin * static_cast<float>(f.time) - static_cast<float>(f.rotation);
		in.shape = shape;
		in.softness = 0;

		if (in.size_px < k_min_size_px)
			return true;

		const float reach = in.size_px * 0.72f; // half diagonal, covers any rotation
		if (in.screen.x < -reach || in.screen.x > 2.f * f.half_window.x + reach ||
			in.screen.y < -reach || in.screen.y > 2.f * f.half_window.y + reach)
			return true;

		// small things shake the most
		if (f.jitter > 0.f)
			in.screen += brownian_offset(f.time, shake_phase_x, shake_phase_y, shake_rate_a, shake_rate_b,
				f.jitter * k_jitter_px / (1.f + in.size_px / k_jitter_size_ref_px));

		// threads ride the current instead of spinning, with a slight swim wobble
		if (f.align_to_flow && shape == static_cast<int>(BackdropShape::Wisp))
			in.angle = static_cast<float>(ctx.flow_angle - f.rotation) + 0.3f * static_cast<float>(std::sin(f.time * 2.0 + wander_phase_x));

		const float size_fade = std::min(in.size_px / k_full_alpha_size_px, 1.f);
		const float breathe = 0.7f + 0.3f * static_cast<float>(std::sin(f.time * breathe_rate + breathe_phase));
		// A bigger sprite is spread over more area, so divide by the area gain: out of focus highlights
		// get bigger and fainter, and the total light stays the same. growth = 1 changes nothing.
		const float alpha = layer.alpha * f.intensity * tile.weight * base_alpha * size_fade * breathe / (ctx.growth * ctx.growth);

		// How soft this sprite is. With depth of field off this is the old hard test, so the result is
		// exactly the old single quad. With it on, the same test becomes a cross-fade (see soft_weight).
		const float soft_weight = f.dof ? lens_focus::soft_weight(soft_roll, ctx.soft_chance)
			: (soft_roll < layer.soft_chance ? 1.f : 0.f);

		// Light blockers go to the dark batch: colourless, they remove light instead of adding it.
		const bool dark = out.dark && ctx.index >= k_first_dark_layer && f.dark_objects > 0.f
			&& dark_roll < k_dark_chance[static_cast<size_t>(shape)] * f.dark_objects;
		if (dark && out.dark->size() + 2 * k_verts_per_quad > out.max_dark_verts)
			return true;

		const float strength = dark ? std::min(alpha * k_dark_gain, k_dark_max_alpha) : alpha;
		std::vector<sf::Vertex>& target = dark ? *out.dark : out.verts;

		sf::Color color = dark ? sf::Color::White : ctx.tint[tint_roll < 0.62f ? 0 : (tint_roll < 0.88f ? 1 : 2)];
		const auto emit_variant = [&](const int softness, const float weight)
			{
				if (weight < k_min_weight)
					return;

				const auto alpha_byte = static_cast<std::uint8_t>(std::clamp(strength * weight, 0.f, 1.f) * 255.f + 0.5f);
				if (alpha_byte == 0)
					return;

				color.a = alpha_byte;
				in.softness = softness;
				push_quad(target, in, color);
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

		const sf::Vector2<double> reach = ctx.view.half_extent();   // world box containing the rotated screen
		const double half_w = reach.x;
		const double half_h = reach.y;

		// Sprites overhang their tile, defocused ones overhang more, and currents carry them further.
		const int    pad = static_cast<int>(std::ceil(layer.size_max * 0.5f * ctx.growth + layer.wobble
			+ f.swirl * k_swirl_tiles));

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

		const sf::Vector2<double> center{ f.center.x - offset.x, f.center.y - offset.y };
		const LayerCtx ctx{ .layer = layer, .index = index, .scale = scale,
							.center = center,
							.tint = make_tints(f.palette, layer.fog),
							.soft_chance = soft_chance, .growth = growth,
							.flow_angle = drift_angle(index, f.time, f.flow_shear),
							.view = CameraFrame{ center,{ f.half_window.x, f.half_window.y }, scale,
												 std::cos(f.rotation), std::sin(f.rotation),
												 { f.pivot.x, f.pivot.y } } };

		emit_octave(out, f, ctx, k0, 1.f - s);
		emit_octave(out, f, ctx, k0 + 1, s);
	}
}