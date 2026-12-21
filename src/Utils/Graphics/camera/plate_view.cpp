#include "plate_view.h"

#include <algorithm>
#include <cmath>
#include <imgui.h>

#include "../microscope/imaging/imaging_params.h"

namespace
{
	constexpr unsigned k_size_step = 64;   // the texture grows and shrinks in steps, so it is rarely reallocated

	// Dish shape, as fractions of the world radius. The max values are fractions of the window height,
	// so the glass stays on screen when zoomed in.
	constexpr float k_dish = 1.03f;
	constexpr float k_height = 0.06f, k_max_height = 0.25f;
	constexpr float k_thick = 0.015f, k_max_thick = 0.03f;
	constexpr float k_base = 0.02f, k_max_base = 0.05f;
	constexpr float k_shadow_offset = 0.05f, k_shadow_soft = 0.08f, k_max_shadow = 0.12f;
	constexpr float k_bench_level = 0.35f;

	// For each screen pixel, find the point of the flat world that lands there
	constexpr const char* k_frag = R"(
uniform sampler2D tex;
uniform vec2  win, flat_size;
uniform float sin_t, cos_t, dist, offset_y;
uniform vec2  dish_center, shadow_offset;
uniform float dish_radius, shadow_soft, fade;
uniform vec3  bench;

void main()
{
    vec2  s  = vec2(gl_FragCoord.x - 0.5 * win.x, 0.5 * win.y - gl_FragCoord.y);
    float qy = s.y * dist / (dist * cos_t + s.y * sin_t);
    float qx = s.x * (dist - qy * sin_t) / dist;
    vec2  q  = vec2(qx, qy);

    vec2 px = vec2(qx, qy - offset_y) + 0.5 * flat_size;              // flat texture pixel, y down
    vec2 uv = (gl_TextureMatrix[0] * vec4(px, 0.0, 1.0)).xy;          // handles the render texture flip
    vec3 world = texture2D(tex, uv).rgb;

    float d      = length(q - dish_center);
    float inside = 1.0 - smoothstep(-1.0, 1.0, (d - dish_radius) / max(fwidth(d), 0.0001));
    float shadow = 1.0 - smoothstep(dish_radius - shadow_soft, dish_radius + shadow_soft,
                                    length(q - dish_center - shadow_offset));
    vec3 dressed = mix(bench * (1.0 - 0.5 * shadow), world, inside);

    gl_FragColor = vec4(mix(world, dressed, fade), 1.0);
}
)";

	unsigned round_up(const float v)
	{
		return (static_cast<unsigned>(std::ceil(v)) + k_size_step - 1) / k_size_step * k_size_step;
	}

	// What an empty pixel looks like after the imaging mode. Uses the CPU reference maths.
	Rgb background_colour(const ImagingStyle& style, const sf::Color clear)
	{
		const Rgb bg{ clear.r / 255.f, clear.g / 255.f, clear.b / 255.f };
		const float L = luma3(bg);
		switch (style.mode)
		{
		case ImagingMode::Darkfield:
			return imaging_mode::darkfield_colour(bg, L, L, imaging_fx::darkfield());
		case ImagingMode::Fluorescence:
			return imaging_mode::fluor_colour(L, imaging_mode::rgb_to_hue(bg), imaging_fx::fluorescence(), style.bleach, 0.f);
		case ImagingMode::PhaseContrast:
			return phase_colour(0.f, 0.f, 0.f, imaging_fx::phase());
		case ImagingMode::StainedBrightfield:
			return imaging_fx::stain().light;
		default:
			return bg;
		}
	}
}

bool PlateView::init()
{
	ok_ = sf::Shader::isAvailable() && composite_.loadFromMemory(k_frag, sf::Shader::Type::Fragment);
	if (ok_)
		composite_.setUniform("tex", sf::Shader::CurrentTexture);
	return ok_;
}

sf::RenderTexture* PlateView::begin(const sf::Vector2u window_size, const sf::View& camera_view, const float zoom,
	const float tilt_deg, const sf::Color clear)
{
	if (!ok_ || window_size.x == 0 || window_size.y == 0 || !(zoom > 0.f))
		return nullptr;

	// sized for the slider angle, so easing in and out does not reallocate
	const plate::FlatArea area = plate::flat_area(std::max(tilt_deg, PlateSettings::angle_deg), window_size);
	const sf::Vector2u size{ round_up(area.size.x), round_up(area.size.y) };
	if (size.x > sf::Texture::getMaximumSize() || size.y > sf::Texture::getMaximumSize())
		return nullptr;

	if (size != flat_size_)
	{
		if (!flat_.resize(size))
		{
			flat_size_ = {};
			return nullptr;
		}
		flat_.setSmooth(true);
		flat_size_ = size;
	}
	offset_y_ = area.offset_y;

	// the area is not centred on the camera: it reaches further towards the far side
	sf::View view;
	view.setSize(sf::Vector2f(size) / zoom);
	view.setRotation(camera_view.getRotation());
	view.setCenter(camera_view.getCenter() + sf::Vector2f{ 0.f, offset_y_ / zoom }.rotatedBy(camera_view.getRotation()));
	flat_.setView(view);
	flat_.clear(clear);
	return &flat_;
}

bool PlateView::present(sf::RenderWindow& window, const float tilt_deg, PostFx& post_fx, const ImagingStyle& style, const Dish& dish)
{
	flat_.display();
	sf::RenderTexture* source = &flat_;
	if (style.mode != ImagingMode::Standard && (processed_.getSize() == flat_size_ || processed_.resize(flat_size_))
		&& post_fx.apply_imaging(flat_.getTexture(), processed_, style, window.getSize()))
	{
		processed_.display();
		source = &processed_;
	}
	source->setSmooth(true);
	static_cast<void>(source->generateMipmap());   // the far side is shrunk; without mipmaps it shimmers

	const sf::Vector2f win(window.getSize());
	const plate::Projection p = plate::Projection::make(tilt_deg, win.y);

	// dish in flat camera pixels
	const float fade = dish.world_radius > 0.f ? std::clamp(tilt_deg / PlateSettings::angle_deg, 0.f, 1.f) : 0.f;
	const sf::Vector2f center = (dish.world_center - dish.camera_center).rotatedBy(sf::degrees(-dish.rotation_deg)) * dish.zoom;
	const float radius = k_dish * dish.world_radius * dish.zoom;
	const float shadow_offset = std::min(k_shadow_offset * radius, k_max_shadow * win.y);
	const float shadow_soft = std::max(std::min(k_shadow_soft * radius, k_max_shadow * win.y), 1.f);
	const Rgb bg = background_colour(style, dish.clear);

	composite_.setUniform("win", win);
	composite_.setUniform("flat_size", sf::Vector2f(flat_size_));
	composite_.setUniform("sin_t", p.sin_t);
	composite_.setUniform("cos_t", p.cos_t);
	composite_.setUniform("dist", p.dist);
	composite_.setUniform("offset_y", offset_y_);
	composite_.setUniform("dish_center", center);
	composite_.setUniform("dish_radius", radius);
	composite_.setUniform("shadow_offset", sf::Vector2f(shadow_offset, shadow_offset));
	composite_.setUniform("shadow_soft", shadow_soft);
	composite_.setUniform("fade", fade);
	composite_.setUniform("bench", sf::Glsl::Vec3(bg.r * k_bench_level, bg.g * k_bench_level, bg.b * k_bench_level));

	const sf::Vertex quad[4] = { { { 0.f, 0.f } },{ { win.x, 0.f } },{ { 0.f, win.y } },{ win } };

	sf::RenderStates states;
	states.blendMode = sf::BlendNone;
	states.texture = &source->getTexture();
	states.shader = &composite_;

	const sf::View saved = window.getView();
	window.setView(window.getDefaultView());
	window.draw(quad, 4, sf::PrimitiveType::TriangleStrip, states);
	if (fade > 0.f)
	{
		// light glass on dark backgrounds, dark edges on bright ones
		const sf::Color glass = luma3(bg) > 0.6f ? sf::Color(60, 70, 85) : sf::Color(200, 225, 255);
		draw_rim(window, p, center, radius, glass, fade);
	}
	window.setView(saved);
	return source == &processed_;
}

void PlateView::draw_rim(sf::RenderWindow& window, const plate::Projection& p, const sf::Vector2f center, const float radius,
	const sf::Color glass, const float fade)
{
	constexpr float k_pi = 3.14159265f;
	const sf::Vector2f win(window.getSize());
	const float height = std::min(k_height / k_dish * radius, k_max_height * win.y);
	const float outer = radius + std::min(k_thick / k_dish * radius, k_max_thick * win.y);
	const float base = -std::min(k_base / k_dish * radius, k_max_base * win.y);

	// enough segments that the polygon stays within about half a pixel of the circle
	const int n = std::clamp(static_cast<int>(k_pi * std::sqrt(outer)), 192, 4096);

	struct Point { sf::Vector2f pos; bool visible; };
	const auto lift = [&](const float r, const float a, const float h) -> Point
		{
			const sf::Vector2f q = center + sf::Vector2f{ std::cos(a), std::sin(a) } * r;
			const float z = p.dist - q.y * p.sin_t - h * p.cos_t;
			if (z <= 0.1f * p.dist)   // behind or too close to the eye
				return { {}, false };
			return { win * 0.5f + sf::Vector2f{ q.x, q.y * p.cos_t - h * p.sin_t } * (p.dist / z), true };
		};

	// reflections are fixed to the light: the angle is screen aligned, so they do not turn with the dish
	const auto shade = [&](const float a, const float level)
		{
			const float side = std::cos(a) * std::cos(a);   // glass looks thicker seen side-on
			const float g1 = std::pow(std::max(std::cos(a + 2.2f), 0.f), 40.f);
			const float g2 = std::pow(std::max(std::cos(a - 0.9f), 0.f), 80.f);
			const float alpha = level * (0.6f + 0.8f * side) + level * 2.f * g1 + level * g2;
			sf::Color c = glass;
			c.a = static_cast<std::uint8_t>(std::clamp(alpha * fade, 0.f, 1.f) * 255.f);
			return c;
		};

	rim_.clear();
	const auto wall = [&](const float r0, const float h0, const float r1, const float h1, const float a0, const float a1, const float level)
		{
			const Point v[4] = { lift(r0, a0, h0), lift(r0, a1, h0), lift(r1, a1, h1), lift(r1, a0, h1) };
			if (!v[0].visible || !v[1].visible || !v[2].visible || !v[3].visible)
				return;
			const sf::Color c0 = shade(a0, level), c1 = shade(a1, level);
			for (const int i : { 0, 1, 2, 0, 2, 3 })
				rim_.push_back({ v[i].pos, (i == 0 || i == 3) ? c0 : c1 });
		};

	for (int i = 0; i < n; ++i)
	{
		const float a0 = 2.f * k_pi * i / n, a1 = 2.f * k_pi * (i + 1) / n;
		const bool far_side = std::sin(a0) < 0.f;   // the nearer wall is drawn second
		if (far_side)
			wall(outer, base, outer, height, a0, a1, 0.09f);
		wall(radius, 0.f, radius, height, a0, a1, 0.09f);
		if (!far_side)
			wall(outer, base, outer, height, a0, a1, 0.09f);
		wall(radius, height, outer, height, a0, a1, 0.1f);   // top lip
	}

	if (!rim_.empty())
		window.draw(rim_.data(), rim_.size(), sf::PrimitiveType::Triangles);
}

void draw_plate_ui()
{
	ImGui::SeparatorText("Plate view");
	ImGui::Checkbox("Tilted view (V)", &PlateSettings::enabled);

	// applied on release, so dragging does not resize the texture every frame
	static float angle = PlateSettings::angle_deg;
	ImGui::SliderFloat("Tilt angle", &angle, 15.f, 45.f, "%.0f deg");
	if (ImGui::IsItemDeactivatedAfterEdit())
		PlateSettings::angle_deg = angle;
}