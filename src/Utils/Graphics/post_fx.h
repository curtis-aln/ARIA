#pragma once

#include <SFML/Graphics.hpp>
#include <algorithm>
#include <array>
#include <cmath>
#include <string>
#include <imgui.h>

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

	// Shared by both shaders. d_scale folds the aspect correction and the corner normalisation into
	// one vec2, so d = 0 at the centre and 1 at the corners for any window shape.
	inline const std::string k_common = R"(
uniform vec2  inv_res;
uniform vec2  d_scale;
uniform float vig_strength, vig_radius, vig_soft;

float corner_dist(vec2 uv) { return length((uv - 0.5) * d_scale); }
float vignette(float d)    { return 1.0 - vig_strength * smoothstep(vig_radius, vig_radius + vig_soft, d); }
)";

	// Depth of field + vignette. Tap offsets are precomputed on the CPU (they're identical for every pixel).
	inline const std::string k_dof_frag = k_common + R"(
uniform sampler2D tex;
uniform vec2  taps[)" + std::to_string(k_taps) + R"(];
uniform float focus_strength, focus_radius, blur_px;

void main()
{
    vec2  uv  = gl_TexCoord[0].xy;
    float d   = corner_dist(uv);
    vec3  col = texture2D(tex, uv).rgb;

    float defocus = focus_strength * smoothstep(focus_radius, 1.0, d) * blur_px;
    if (defocus > 0.3)
    {
        vec2 texel = defocus * inv_res;
        vec3 acc = col;
        for (int i = 0; i < )" + std::to_string(k_taps) + R"(; i++)
            acc += texture2D(tex, uv + taps[i] * texel).rgb;
        col = acc / )" + std::to_string(k_taps + 1) + R"(.0;
    }

    col *= vignette(d);
    gl_FragColor = vec4(col, 1.0);
}
)";

	// Vignette only: no texture read. Drawn with multiply blending over the finished frame, so the
	// whole-frame copy isn't needed.
	inline const std::string k_vig_frag = k_common + R"(
void main()
{
    float v = vignette(corner_dist(gl_FragCoord.xy * inv_res));
    gl_FragColor = vec4(v, v, v, 1.0);
}
)";
}

class PostFx
{
	sf::Shader         dof_shader_;
	sf::Shader         vig_shader_;
	sf::Texture        frame_;
	sf::RectangleShape vig_quad_;
	sf::Vector2u       last_size_{};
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
	void apply(sf::RenderWindow& win, const float zoom)
	{
		using S = PostFxSettings;
		const bool dof = S::focus_enabled && S::focus_strength > 0.f;
		const bool vig = S::vignette_enabled && S::vignette_strength > 0.f;
		if (!ok_ || (!dof && !vig))
			return;                                       // both off = zero cost

		const sf::Vector2u size = win.getSize();
		if (size.x == 0 || size.y == 0)
			return;                                       // minimised

		if (size != last_size_)
			on_size_changed(size);

		const float vig_soft = std::max(S::vignette_softness, 0.01f);
		const float vig_strength = vig ? S::vignette_strength : 0.f;

		const sf::View saved = win.getView();
		win.setView(win.getDefaultView());

		if (dof)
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
				const float t = std::clamp((zoom - 0.03f) / 0.97f, 0.f, 1.f);
				k = 0.35f + 1.25f * (t * t * (3.f - 2.f * t));   // 0.35x zoomed out .. 1.6x zoomed in
			}

			dof_shader_.setUniform("focus_strength", S::focus_strength * k);
			dof_shader_.setUniform("focus_radius", S::focus_radius);
			dof_shader_.setUniform("blur_px", S::focus_max_blur_px * static_cast<float>(size.y) / 1080.f);
			dof_shader_.setUniform("vig_strength", vig_strength);
			dof_shader_.setUniform("vig_radius", S::vignette_radius);
			dof_shader_.setUniform("vig_soft", vig_soft);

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