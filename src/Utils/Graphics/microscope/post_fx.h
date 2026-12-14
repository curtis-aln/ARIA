#pragma once

#include <SFML/Graphics.hpp>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <string>
#include <imgui.h>

#include "lens_fx.h"
#include "imaging_fx.h"

struct PostFxSettings
{
	// Depth of field
	inline static bool  focus_enabled = true;
	inline static float focus_strength = 2.f;    // 0..2 multiplier on blur
	inline static float focus_radius = 0.25f; // 0..0.9 of centre-to-corner that stays sharp
	inline static float focus_max_blur_px = 6.f;    // blur radius at the corners, at 1080p
	inline static bool  focus_tie_zoom = true;   // zoomed in = shallower DoF

	// Vignette
	inline static bool  vignette_enabled = true;
	inline static float vignette_strength = 0.85f;  // 0..1
	inline static float vignette_radius = 0.55f;  // where darkening starts (0 centre, 1 corner)
	inline static float vignette_softness = 0.5f;   // falloff width
};

namespace post_fx_detail
{
	inline constexpr int k_taps = 12;

	// Blur radius in px at 1080p when the world is fully out of focus (before the strength slider).
	inline constexpr float k_world_blur_px = 6.f;

	// Rotation speed of the dim side of the field, radians per second (one turn takes about two minutes).
	inline constexpr double k_tilt_rate = 0.05;
	// Speed of the brightness drift, radians per second (one cycle takes about ten seconds).
	inline constexpr double k_breath_rate = 0.6;

	// Shared by both shaders. d_scale folds the aspect correction and the corner normalisation into
	// one vec2, so d = 0 at the centre and 1 at the corners for any window shape.
	//
	// Illumination only ever darkens (the result is in [1 - tilt, 1]) so that it also works in the
	// multiply-blended vignette-only pass, where a value above 1 would be clamped away.
	inline const std::string k_common = R"(
uniform vec2  inv_res;
uniform vec2  d_scale;
uniform float vig_strength, vig_radius, vig_soft;
uniform vec2  illum_dir;
uniform float illum_bias;

float corner_dist(vec2 uv) { return length((uv - 0.5) * d_scale); }
float vignette(float d)    { return 1.0 - vig_strength * smoothstep(vig_radius, vig_radius + vig_soft, d); }

// sp is the screen position in 0..1. Uses gl_FragCoord-based coordinates in both shaders so the
// uneven lighting does not flip when the frame copy path is switched on or off.
float illumination(vec2 sp) { return illum_bias + dot(sp - 0.5, illum_dir); }
)";

	// Imaging modes. Must come after tex / taps / hash12 / fetch. Mirrors image_mode.h; k_taps must be 12.
	inline const std::string k_imaging = R"(
uniform int   img_mode;
uniform vec4  img_p0, img_p1;
uniform vec3  img_c0, img_c1, img_c2;
uniform float img_bleach;
uniform vec2  img_stain;
uniform vec3  img_bg;

float luma3(vec3 c) { return dot(c, vec3(0.299, 0.587, 0.114)); }

vec3 ramp3(float v, vec3 a, vec3 b, vec3 c)
{
    v = clamp(v, 0.0, 1.0);
    if (v < 0.35) return a * (v / 0.35);
    if (v < 0.75) return mix(a, b, (v - 0.35) / 0.4);
    return mix(b, c, (v - 0.75) / 0.25);
}

// Mean luma of the 12-tap disc of radius r px, with the clear colour removed.
float ring_luma(vec2 uv, float r, vec3 bg)
{
    vec2 texel = r * inv_res;
    float s = 0.0;
    for (int i = 0; i < 12; i++)
        s += luma3(max(texture2D(tex, uv + taps[i] * texel).rgb - bg, 0.0));
    return s / 12.0;
}

vec2 rgb_to_hs(vec3 c)
{
    float mx = max(c.r, max(c.g, c.b));
    float mn = min(c.r, min(c.g, c.b));
    float d  = mx - mn;
    if (d < 1e-6) return vec2(0.0);
    float h;
    if (mx == c.r)      h = mod((c.g - c.b) / d, 6.0);
    else if (mx == c.g) h = (c.b - c.r) / d + 2.0;
    else                h = (c.r - c.g) / d + 4.0;
    return vec2(fract(h / 6.0), d / mx);
}

float hwin(float h, float c, float width, float gate)
{
    float d = abs(h - c);
    d = min(d, 1.0 - d);
    return (1.0 - smoothstep(0.0, width, d)) * gate;
}

vec3 imaging(vec3 col, vec2 uv)
{
    if (img_mode == 1)   // darkfield: p0 = rim, body, glow, edge_px | p1.x = hue_keep | c = ramp
    {
        float L    = luma3(col);
        float ring = ring_luma(uv, img_p0.w, vec3(0.0));
        float v    = clamp(L * img_p0.y + max(L - ring, 0.0) * img_p0.x + ring * img_p0.z, 0.0, 1.0);
        vec3 tinted = ramp3(v, img_c0, img_c1, img_c2);
        vec3 keep   = col * (v / max(L, 0.001));
        return clamp(mix(tinted, keep, img_p1.x), 0.0, 1.0);
    }
    if (img_mode == 2)   // fluorescence: p0 = gain, gamma, noise, multi | p1 = hue centres, width | c = emission
    {
        float L   = luma3(col);
        float sig = pow(max(L, 0.0), img_p0.y) * img_p0.x * img_bleach;
        vec3 w = vec3(1.0, 0.0, 0.0);
        if (img_p0.w > 0.5)
        {
            vec2  hs   = rgb_to_hs(col);
            float gate = smoothstep(0.12, 0.30, hs.y);
            float wd   = max(img_p1.w, 0.001);
            w = vec3(hwin(hs.x, img_p1.x, wd, gate), hwin(hs.x, img_p1.y, wd, gate), hwin(hs.x, img_p1.z, wd, gate));
            float sum = w.x + w.y + w.z;
            if (sum > 1.0) { w /= sum; sum = 1.0; }
            w.x += 1.0 - sum;
        }
        vec3  emit = img_c0 * w.x + img_c1 * w.y + img_c2 * w.z;
        float n    = (hash12(floor(gl_FragCoord.xy) + grain_seed) - 0.5) * img_p0.z * sqrt(sig + 0.02);
        return clamp(emit * (sig + n), 0.0, 1.0);
    }
    if (img_mode == 3)   // phase: p0 = grey, body, halo, shade | p1 = r_in, r_out, polarity | c0 = tint
    {
        float L  = luma3(max(col - img_bg, 0.0));
        float Li = ring_luma(uv, img_p1.x, img_bg);
        float Lo = ring_luma(uv, img_p1.y, img_bg);
        float v  = img_p0.x + img_p1.z * (-L * img_p0.y + max(Li - L, 0.0) * img_p0.z + max(Lo - Li, 0.0) * img_p0.w);
        return clamp(img_c0 * clamp(v, 0.0, 1.0), 0.0, 1.0);
    }
    if (img_mode == 4)   // stained: p0 = strength, vibrance, edge_dark, edge_px | p1 = core lo/hi, body lo/hi | c = kA, kB, light
    {
        float L    = luma3(max(col - img_bg, 0.0));
        float ring = (img_p0.z > 0.0) ? ring_luma(uv, img_p0.w, img_bg) : 0.0;
        float edge = max(L - ring, 0.0);
        float core = smoothstep(img_p1.x, img_p1.y, L);
        float body = smoothstep(img_p1.z, img_p1.w, L) * (1.0 - core);
        vec3  ab   = (img_c0 * core * img_stain.x + img_c1 * body * img_stain.y) * img_p0.x + vec3(edge * img_p0.z);
        vec3  t    = img_c2 * exp(-ab);
        vec3  neutral = img_c2 * (luma3(t) / max(luma3(img_c2), 0.001));
        return clamp(mix(neutral, t, img_p0.y), 0.0, 1.0);
    }
    return col;
}
)";

	// Depth of field + chromatic aberration + vignette + uneven lighting + grain.
	// Tap offsets are precomputed on the CPU (they're identical for every pixel).
	inline const std::string k_dof_frag = k_common + R"(
uniform sampler2D tex;
uniform vec2  taps[)" + std::to_string(k_taps) + R"(];
uniform float focus_strength, focus_radius, blur_px, world_blur_px;
uniform float ca_px;
uniform float grain_amount, grain_size;
uniform vec2  grain_seed;

// Cheap hash with good precision for pixel coordinates up to a few thousand.
float hash12(vec2 p)
{
    vec3 p3 = fract(vec3(p.xyx) * 0.1031);
    p3 += dot(p3, p3.yzx + 33.33);
    return fract((p3.x + p3.y) * p3.z);
}

// Red and blue are read either side of green along the radius. With ca_px = 0 this is one plain read.
vec3 fetch(vec2 p, vec2 shift)
{
    if (ca_px <= 0.0)
        return texture2D(tex, p).rgb;
        return vec3(texture2D(tex, p + shift).r, texture2D(tex, p).g, texture2D(tex, p - shift).b);
}
)" + k_imaging + R"(
void main()
{
    vec2  uv = gl_TexCoord[0].xy;
    float d  = corner_dist(uv);

    // Lateral colour error: zero on the axis, ca_px pixels at the corner, growing with d squared.
    vec2 radial = (uv - 0.5) / inv_res;
    radial /= max(length(radial), 0.0001);
    vec2 shift = radial * (ca_px * d * d) * inv_res;

    vec3 col = fetch(uv, shift);

    float defocus = max(focus_strength * smoothstep(focus_radius, 1.0, d) * blur_px, world_blur_px);
    if (defocus > 0.3)
    {
        vec2 texel = defocus * inv_res;
        vec3 acc = col;
        for (int i = 0; i < )" + std::to_string(k_taps) + R"(; i++)
            acc += fetch(uv + taps[i] * texel, shift);
        col = acc / )" + std::to_string(k_taps + 1) + R"(.0;
    }

	if (img_mode != 0) col = imaging(col, uv);

    col *= vignette(d) * illumination(gl_FragCoord.xy * inv_res);

    // Grain is re-rolled every frame (grain_seed changes) and fades out as the pixel gets brighter.
    float lum = dot(col, vec3(0.299, 0.587, 0.114));
    float n   = hash12(floor(gl_FragCoord.xy / grain_size) + grain_seed) - 0.5;
    col += n * grain_amount * (1.0 - lum);

    gl_FragColor = vec4(col, 1.0);
}
)";

	// Vignette and uneven lighting only: no texture read. Drawn with multiply blending over the finished
	// frame, so the whole-frame copy isn't needed.
	inline const std::string k_vig_frag = k_common + R"(
void main()
{
    vec2  sp = gl_FragCoord.xy * inv_res;
    float v  = vignette(corner_dist(sp)) * illumination(sp);
    gl_FragColor = vec4(v, v, v, 1.0);
}
)";

	inline double fract(const double x) { return x - std::floor(x); }
}

class PostFx
{
	sf::Shader         dof_shader_;
	sf::Shader         vig_shader_;
	sf::Texture        frame_;
	sf::RectangleShape vig_quad_;
	sf::Vector2u       last_size_{};
	std::uint64_t      frame_count_ = 0;   // drives the grain, so it re-rolls every frame even if time is paused
	bool               ok_ = false;

	// Everything that only depends on the window size.
	void on_size_changed(const sf::Vector2u size)
	{
		const float w = static_cast<float>(size.x);
		const float h = static_cast<float>(size.y);
		const float aspect = w / h;
		const float inv = 1.f / (0.5f * std::sqrt(aspect * aspect + 1.f));

		for (sf::Shader* s : { &dof_shader_, &vig_shader_ })
		{
			s->setUniform("inv_res", sf::Vector2f(1.f / w, 1.f / h));
			s->setUniform("d_scale", sf::Vector2f(aspect * inv, inv));
		}
		vig_quad_.setSize(sf::Vector2f(size));
		last_size_ = size;
	}

	static void upload_imaging(sf::Shader& sh, const ImagingStyle& st, const sf::Vector2u size)
	{
		using S = ImagingSettings;
		namespace im = imaging_mode;
		using V3 = sf::Glsl::Vec3;
		using V4 = sf::Glsl::Vec4;

		sh.setUniform("img_mode", static_cast<int>(st.mode));
		if (st.mode == ImagingMode::Standard)
			return;

		const float sc = static_cast<float>(size.y) / 1080.f;   // pixel radii are defined at 1080p
		V4 p0(0.f, 0.f, 0.f, 0.f), p1(0.f, 0.f, 0.f, 0.f);
		Rgb c0{ 0.f, 0.f, 0.f }, c1 = c0, c2 = c0;

		switch (st.mode)
		{
		case ImagingMode::Darkfield:
		{
			const im::DarkfieldParams d;
			p0 = V4(S::df_rim_gain, S::df_body_gain, S::df_glow_gain, std::max(S::df_edge_px * sc, 0.5f));
			p1 = V4(S::df_hue_keep, 0.f, 0.f, 0.f);
			c0 = d.c0; c1 = d.c1; c2 = d.c2;
			break;
		}
		case ImagingMode::Fluorescence:
		{
			const im::FluorParams f;
			const auto cube = static_cast<FluorCube>(std::clamp(S::fl_cube, 0, 4));
			const bool multi = cube == FluorCube::Multi;
			const auto m = im::multi_cube_colours();
			c0 = multi ? m[0] : im::cube_colour(cube);
			c1 = multi ? m[1] : c0;
			c2 = multi ? m[2] : c0;
			p0 = V4(S::fl_gain, S::fl_gamma, S::fl_noise, multi ? 1.f : 0.f);
			p1 = V4(f.hue_centre[0], f.hue_centre[1], f.hue_centre[2], f.hue_width);
			break;
		}
		case ImagingMode::PhaseContrast:
		{
			const float r_in = std::max(S::ph_r_in_px * sc, 0.5f);
			p0 = V4(S::ph_grey, S::ph_body_gain, S::ph_halo_gain, S::ph_shade_gain);
			p1 = V4(r_in, std::max(S::ph_r_out_px * sc, r_in + 0.5f), S::ph_polarity >= 0 ? 1.f : -1.f, 0.f);
			c0 = S::ph_filter == 1 ? Rgb{ 0.85f, 1.00f, 0.80f } : S::ph_filter == 2 ? Rgb{ 1.00f, 0.93f, 0.80f } : Rgb{ 1.f, 1.f, 1.f };
			break;
		}
		case ImagingMode::StainedBrightfield:
		{
			const im::Dye custom{ "Custom",{ S::st_custom_a[0], S::st_custom_a[1], S::st_custom_a[2] },
											 { S::st_custom_b[0], S::st_custom_b[1], S::st_custom_b[2] } };
			const im::Dye& dye = S::st_dye == static_cast<int>(StainPreset::Custom) ? custom : im::dye_of(static_cast<StainPreset>(S::st_dye));
			const float core_lo = std::clamp(S::st_core_lo, 0.f, 0.97f), body_lo = std::clamp(S::st_body_lo, 0.f, 0.97f);
			p0 = V4(S::st_strength, S::st_vibrance, S::st_edge_dark, std::max(S::st_edge_px * sc, 0.5f));
			p1 = V4(core_lo, std::max(S::st_core_hi, core_lo + 0.02f), body_lo, std::max(S::st_body_hi, body_lo + 0.02f));
			c0 = im::stain_absorbance(dye.a);
			c1 = im::stain_absorbance(dye.b);
			c2 = im::StainParams{}.light;
			break;
		}
		default: break;
		}

		sh.setUniform("img_p0", p0);
		sh.setUniform("img_p1", p1);
		sh.setUniform("img_c0", V3(c0.r, c0.g, c0.b));
		sh.setUniform("img_c1", V3(c1.r, c1.g, c1.b));
		sh.setUniform("img_c2", V3(c2.r, c2.g, c2.b));
		sh.setUniform("img_bleach", st.bleach);
		sh.setUniform("img_stain", sf::Vector2f(st.stain_a, st.stain_b));
		sh.setUniform("img_bg", V3(st.clear.r, st.clear.g, st.clear.b));
	}

public:
	// Needs a live GL context (create the window first).
	bool init()
	{
		using namespace post_fx_detail;

		ok_ = sf::Shader::isAvailable()
			&& dof_shader_.loadFromMemory(k_dof_frag, sf::Shader::Type::Fragment)
			&& vig_shader_.loadFromMemory(k_vig_frag, sf::Shader::Type::Fragment);
		if (!ok_)
			return false;

		dof_shader_.setUniform("tex", sf::Shader::CurrentTexture);

		// Golden-angle disc, identical for every pixel
		std::array<sf::Vector2f, k_taps> taps;
		for (int i = 0; i < k_taps; ++i)
		{
			const float a = static_cast<float>(i) * 2.39996323f;
			const float r = std::sqrt((static_cast<float>(i) + 0.5f) / static_cast<float>(k_taps));
			taps[i] = { std::cos(a) * r, std::sin(a) * r };
		}
		dof_shader_.setUniformArray("taps", taps.data(), taps.size());

		frame_.setSmooth(true);   // DoF taps land between texels; nearest filtering looks blocky
		vig_quad_.setFillColor(sf::Color::White);
		last_size_ = {};          // force a size-uniform upload on the first apply()
		return true;
	}

	// Call after the world is drawn, before ImGui renders and before display().
	// time_s is any steadily increasing clock in seconds; it only drives the slow lighting drift.
	void apply(sf::RenderWindow& win, const float zoom, const float time_s = 0.f, const float world_defocus = 0.f, const ImagingStyle& style = ImagingStyle{})
	{
		using S = PostFxSettings;
		using L = LensSettings;
		using namespace post_fx_detail;

		const bool dof = S::focus_enabled && S::focus_strength > 0.f;
		const bool vig = S::vignette_enabled && S::vignette_strength > 0.f;

		// Lens effects, with the master switch folded in so everything below just reads these.
		const float ca = L::enabled ? std::max(L::chromatic_px, 0.f) : 0.f;
		const float grain = (L::enabled ? std::max(L::grain, 0.f) : 0.f) * style.grain_mul;
		const bool  img_on = style.mode != ImagingMode::Standard;
		const float tilt = L::enabled ? std::clamp(L::illum_gradient, 0.f, 1.f) : 0.f;
		const float breath = L::enabled ? std::clamp(L::illum_breathing, 0.f, 1.f) : 0.f;
		const bool  uneven = tilt > 0.f || breath > 0.f;

		// Chromatic aberration and grain need to read the scene, so they need the frame copy.
		// Vignette and uneven lighting only darken, so they can still use the copy-free multiply pass.
		const bool world_blurred = world_defocus > 0.01f;
		const bool needs_frame = dof || world_blurred || ca > 0.f || grain > 0.f || img_on;
		if (!ok_ || (!needs_frame && !vig && !uneven))
			return;                                       // everything off = zero cost

		const sf::Vector2u size = win.getSize();
		if (size.x == 0 || size.y == 0)
			return;                                       // minimised

		if (size != last_size_)
			on_size_changed(size);
		++frame_count_;

		const float vig_soft = std::max(S::vignette_softness, 0.01f);
		const float vig_strength = vig ? S::vignette_strength * style.vignette_mul : 0.f;

		// Uneven lighting: the dim side rotates slowly, and the whole field breathes a little.
		// illumination() = gain * (1 - tilt/2 + tilt * dot(centred_pos, dir)), dir scaled so that dot is in [-0.5, 0.5]
		const double t = static_cast<double>(time_s);
		float dx = static_cast<float>(std::cos(t * k_tilt_rate));
		float dy = static_cast<float>(std::sin(t * k_tilt_rate));
		const float dir_norm = std::abs(dx) + std::abs(dy);   // >= 1, never zero
		dx /= dir_norm;
		dy /= dir_norm;
		const float gain = 1.f - breath * static_cast<float>(0.5 + 0.5 * std::sin(t * k_breath_rate));
		const sf::Vector2f illum_dir{ dx * tilt * gain, dy * tilt * gain };
		const float illum_bias = gain * (1.f - 0.5f * tilt);

		const sf::View saved = win.getView();
		win.setView(win.getDefaultView());

		if (needs_frame)
		{
			if (frame_.getSize() != size)
			{
				if (!frame_.resize(size))
				{
					win.setView(saved);
					return;
				}
				frame_.setSmooth(true);
			}
			frame_.update(win);                           // copy the finished world frame

			// Focus knob: higher magnification -> shallower depth of field
			float k = 1.f;
			if (S::focus_tie_zoom)
			{
				const float tz = std::clamp((zoom - 0.03f) / 0.97f, 0.f, 1.f);
				k = 0.35f + 1.25f * (tz * tz * (3.f - 2.f * tz));   // 0.35x zoomed out .. 1.6x zoomed in
			}

			// Different fractions of the golden ratio conjugates keep the two seed axes from correlating.
			const double f = static_cast<double>(frame_count_);
			const sf::Vector2f grain_seed{ static_cast<float>(fract(f * 0.7548776662) * 1000.0),
										   static_cast<float>(fract(f * 0.5698402909) * 1000.0) };

			// focus_strength 0 skips the blur loop entirely when only the lens effects are on
			dof_shader_.setUniform("focus_strength", dof ? S::focus_strength * k : 0.f);
			dof_shader_.setUniform("focus_radius", S::focus_radius);
			dof_shader_.setUniform("blur_px", S::focus_max_blur_px * static_cast<float>(size.y) / 1080.f);
			dof_shader_.setUniform("world_blur_px", std::max(world_defocus, 0.f) * k_world_blur_px * static_cast<float>(size.y) / 1080.f);
			dof_shader_.setUniform("vig_strength", vig_strength);
			dof_shader_.setUniform("vig_radius", S::vignette_radius);
			dof_shader_.setUniform("vig_soft", vig_soft);
			dof_shader_.setUniform("illum_dir", illum_dir);
			dof_shader_.setUniform("illum_bias", illum_bias);
			dof_shader_.setUniform("ca_px", ca);
			dof_shader_.setUniform("grain_amount", grain);
			dof_shader_.setUniform("grain_size", std::max(L::grain_size_px, 0.5f));
			dof_shader_.setUniform("grain_seed", grain_seed);

			upload_imaging(dof_shader_, style, size);

			sf::RenderStates rs;
			rs.shader = &dof_shader_;
			rs.blendMode = sf::BlendNone;                 // overwrite, don't blend with the unprocessed frame
			win.draw(sf::Sprite(frame_), rs);
		}
		else
		{
			vig_shader_.setUniform("vig_strength", vig_strength);
			vig_shader_.setUniform("vig_radius", S::vignette_radius);
			vig_shader_.setUniform("vig_soft", vig_soft);
			vig_shader_.setUniform("illum_dir", illum_dir);
			vig_shader_.setUniform("illum_bias", illum_bias);

			sf::RenderStates rs;
			rs.shader = &vig_shader_;
			rs.blendMode = sf::BlendMultiply;             // darken in place: no frame copy, no texture read
			win.draw(vig_quad_, rs);
		}

		win.setView(saved);
	}
};

// Call from inside any tab's draw()
inline void draw_post_fx_ui()
{
	using S = PostFxSettings;
	ImGui::SeparatorText("Microscope");

	ImGui::Checkbox("Focus (depth of field)", &S::focus_enabled);
	ImGui::BeginDisabled(!S::focus_enabled);
	ImGui::SliderFloat("Blur strength", &S::focus_strength, 0.f, 2.f);
	ImGui::SliderFloat("Sharp radius", &S::focus_radius, 0.f, 0.9f);
	ImGui::SliderFloat("Max blur (px)", &S::focus_max_blur_px, 0.f, 20.f);
	ImGui::Checkbox("Tie to zoom", &S::focus_tie_zoom);
	ImGui::EndDisabled();

	ImGui::Checkbox("Vignette", &S::vignette_enabled);
	ImGui::BeginDisabled(!S::vignette_enabled);
	ImGui::SliderFloat("Vignette strength", &S::vignette_strength, 0.f, 1.f);
	ImGui::SliderFloat("Vignette radius", &S::vignette_radius, 0.f, 1.f);
	ImGui::SliderFloat("Vignette softness", &S::vignette_softness, 0.05f, 1.f);
	ImGui::EndDisabled();
}