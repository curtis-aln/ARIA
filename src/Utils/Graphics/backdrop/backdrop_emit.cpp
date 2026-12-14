#include "backdrop_emit.h"

#include <algorithm>
#include <cmath>

#include "backdrop_atlas.h"
#include "backdrop_hash.h"
#include "../microscope/lens/lens_focus.h"

namespace
{
	constexpr float k_two_pi = 6.2831853f;

	constexpr float k_min_size_px = 1.5f;        // smaller sprites are culled
	constexpr float k_full_alpha_size_px = 5.f;  // below this they fade out so they don't shimmer
	constexpr float k_min_weight = 0.02f;        // a cross-fade quad lighter than this is not worth drawing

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