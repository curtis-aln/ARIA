#include "post_fx.h"

#include <algorithm>
#include <array>
#include <cmath>

#include "post_fx_settings.h"
#include "post_fx_shaders.h"

#include "../imaging/darkfield.h"
#include "../imaging/fluorescence.h"
#include "../imaging/phase_contrast.h"
#include "../imaging/stain.h"
#include "../imaging/imaging_settings.h"
#include "../lens/lens_settings.h"

namespace
{
	// Blur radius in px at 1080p when the world is fully out of focus (before the strength slider).
	constexpr float k_world_blur_px = 6.f;

	// Rotation speed of the dim side of the field, radians per second (one turn takes about two minutes).
	constexpr double k_tilt_rate = 0.05;
	// Speed of the brightness drift, radians per second (one cycle takes about ten seconds).
	constexpr double k_breath_rate = 0.6;

	double fract(const double x) { return x - std::floor(x); }
}

// Everything that only depends on the window size.
void PostFx::on_size_changed(const sf::Vector2u size)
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

void PostFx::upload_imaging(sf::Shader& sh, const ImagingStyle& st, const sf::Vector2u size)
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
		const DarkfieldParams d;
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
		const Dye custom{ "Custom",{ S::st_custom_a[0], S::st_custom_a[1], S::st_custom_a[2] },
										 { S::st_custom_b[0], S::st_custom_b[1], S::st_custom_b[2] } };
		const Dye& dye = S::st_dye == static_cast<int>(StainPreset::Custom) ? custom : dye_of(static_cast<StainPreset>(S::st_dye));
		const float core_lo = std::clamp(S::st_core_lo, 0.f, 0.97f), body_lo = std::clamp(S::st_body_lo, 0.f, 0.97f);
		p0 = V4(S::st_strength, S::st_vibrance, S::st_edge_dark, std::max(S::st_edge_px * sc, 0.5f));
		p1 = V4(core_lo, std::max(S::st_core_hi, core_lo + 0.02f), body_lo, std::max(S::st_body_hi, body_lo + 0.02f));
		c0 = stain_absorbance(dye.a);
		c1 = stain_absorbance(dye.b);
		c2 = StainParams{}.light;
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

bool PostFx::init()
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

	img_ok_ = img_shader_.loadFromMemory(k_img_frag, sf::Shader::Type::Fragment);
	if (img_ok_)
	{
		img_shader_.setUniform("tex", sf::Shader::CurrentTexture);
		img_shader_.setUniformArray("taps", taps.data(), taps.size());
	}

	frame_.setSmooth(true);   // DoF taps land between texels; nearest filtering looks blocky
	vig_quad_.setFillColor(sf::Color::White);
	last_size_ = {};          // force a size-uniform upload on the first apply()
	return true;
}

bool PostFx::apply_imaging(const sf::Texture& src, sf::RenderTarget& dst, const ImagingStyle& style, const sf::Vector2u window_size)
{
	if (!img_ok_ || style.mode == ImagingMode::Standard)
		return false;

	const sf::Vector2f size(src.getSize());
	const double f = static_cast<double>(++frame_count_);
	img_shader_.setUniform("inv_res", sf::Vector2f(1.f / size.x, 1.f / size.y));
	img_shader_.setUniform("grain_seed", sf::Vector2f(static_cast<float>(fract(f * 0.7548776662) * 1000.0),
		static_cast<float>(fract(f * 0.5698402909) * 1000.0)));
	upload_imaging(img_shader_, style, window_size);   // window size keeps pixel radii at their on-screen scale

	sf::RenderStates rs;
	rs.shader = &img_shader_;
	rs.blendMode = sf::BlendNone;
	dst.setView(dst.getDefaultView());
	dst.draw(sf::Sprite(src), rs);
	return true;
}

void PostFx::apply(sf::RenderWindow& win, const float zoom, const float time_s, const float world_defocus, const ImagingStyle& style)
{
	using S = PostFxSettings;
	using L = LensSettings;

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