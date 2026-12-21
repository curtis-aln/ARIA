#include "infinite_grid.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <imgui.h>

#include "../camera/camera_frame.h"

namespace
{
	grid_levels::Params current_params()
	{
		using S = InfiniteGridSettings;
		return { .levels = S::levels, .subdivision = S::subdivision, .base_spacing = static_cast<double>(S::base_spacing),
			.fine_px = S::fine_px, .minor_alpha = S::minor_alpha, .major_alpha = S::major_alpha,
			.max_depth = S::max_depth, .fade_start_zoom = S::fade_start_zoom, .fade_end_zoom = S::fade_end_zoom };
	}

	void push_quad(std::vector<sf::Vertex>& out, const float x0, const float y0, const float x1, const float y1, const sf::Color color)
	{
		out.push_back({ { x0, y0 }, color });
		out.push_back({ { x1, y0 }, color });
		out.push_back({ { x1, y1 }, color });
		out.push_back({ { x0, y0 }, color });
		out.push_back({ { x1, y1 }, color });
		out.push_back({ { x0, y1 }, color });
	}

	// Left or top edge, in pixels, of a line `thickness` wide centred on `pos`. Rounding it to a whole pixel keeps the
	// line covering exactly `thickness` pixels instead of smearing across neighbours.
	float snap_edge(const double pos, const int thickness)
	{
		return static_cast<float>(std::floor(pos - 0.5 * thickness + 0.5));
	}

	// A line from a to b in pixels, `half` wide each side, with a one pixel feather on both edges: a rotated line
// cannot snap to the pixel grid, so it is anti-aliased instead
	void push_line(std::vector<sf::Vertex>& out, const sf::Vector2f a, const sf::Vector2f b, const float half, const sf::Color color)
	{
		const sf::Vector2f d = b - a;
		const float len = std::sqrt(d.x * d.x + d.y * d.y);
		if (len < 0.0001f)
			return;

		const sf::Vector2f n = sf::Vector2f{ -d.y, d.x } / len;
		const float offset[4] = { -half - 1.f, -half, half, half + 1.f };
		const sf::Color clear{ color.r, color.g, color.b, 0 };
		const sf::Color col[4] = { clear, color, color, clear };

		for (int i = 0; i < 3; ++i)
		{
			const sf::Vertex a0{ a + n * offset[i], col[i] }, a1{ a + n * offset[i + 1], col[i + 1] };
			const sf::Vertex b0{ b + n * offset[i], col[i] }, b1{ b + n * offset[i + 1], col[i + 1] };
			out.push_back(a0); out.push_back(a1); out.push_back(b1);
			out.push_back(a0); out.push_back(b1); out.push_back(b0);
		}
	}
}



void InfiniteGrid::update(const sf::Vector2u size, const sf::Vector2f center, const float zoom, const float rotation_degrees)
{
	using S = InfiniteGridSettings;

	if (!S::enabled || size.x == 0 || size.y == 0 || !(zoom > 0.f))
	{
		m_vertices_.clear();
		m_has_key_ = false;
		return;
	}

	const Key key{ size, center, zoom, current_params(), S::color, std::max(S::line_px, 1), rotation_degrees };
	if (m_has_key_ && key == m_key_)
		return;   // nothing moved or changed, so last frame's vertices are still right
	m_key_ = key;
	m_has_key_ = true;

	const auto width = static_cast<double>(size.x);
	const auto height = static_cast<double>(size.y);
	const auto cx = static_cast<double>(center.x);
	const auto cy = static_cast<double>(center.y);
	const auto scale = static_cast<double>(zoom);
	const auto thickness = static_cast<float>(key.thickness);

	m_pixel_view_ = sf::View(sf::FloatRect({ 0.f, 0.f }, sf::Vector2f(size)));
	m_vertices_.clear();
	m_vertices_.reserve(static_cast<std::size_t>(static_cast<float>(size.x + size.y) / std::max(key.params.fine_px, 1.f) * 2.f + 16.f) * 6);

	const grid_levels::Levels levels = grid_levels::compute(scale, key.params);
	const auto colour_with = [&](const float alpha)
		{
			return sf::Color(key.color.r, key.color.g, key.color.b,
				static_cast<std::uint8_t>(std::clamp(alpha * static_cast<float>(key.color.a) + 0.5f, 0.f, 255.f)));
		};

	// Vertical lines: world x to screen x
	const CameraFrame cam = CameraFrame::make(size, center, zoom, rotation_degrees);
	if (!cam.is_upright())
	{
		const sf::Vector2<double> reach = cam.half_extent();
		const float half = 0.5f * thickness;

		grid_levels::for_each_line(levels, cx - reach.x, cx + reach.x,
			[&](const double world_x, const float alpha)
			{
				const sf::Color colour = colour_with(alpha);
				if (colour.a != 0)
					push_line(m_vertices_, cam.to_screen(world_x, cy - reach.y), cam.to_screen(world_x, cy + reach.y), half, colour);
			});

		grid_levels::for_each_line(levels, cy - reach.y, cy + reach.y,
			[&](const double world_y, const float alpha)
			{
				const sf::Color colour = colour_with(alpha);
				if (colour.a != 0)
					push_line(m_vertices_, cam.to_screen(cx - reach.x, world_y), cam.to_screen(cx + reach.x, world_y), half, colour);
			});
		return;
	}

	grid_levels::for_each_line(levels, cx - 0.5 * width / scale, cx + 0.5 * width / scale,
		[&](const double world_x, const float alpha)
		{
			const sf::Color colour = colour_with(alpha);
			if (colour.a == 0)
				return;
			const float x = snap_edge((world_x - cx) * scale + 0.5 * width, key.thickness);
			push_quad(m_vertices_, x, 0.f, x + thickness, static_cast<float>(height), colour);
		});

	// Horizontal lines: world y to screen y
	grid_levels::for_each_line(levels, cy - 0.5 * height / scale, cy + 0.5 * height / scale,
		[&](const double world_y, const float alpha)
		{
			const sf::Color colour = colour_with(alpha);
			if (colour.a == 0)
				return;
			const float y = snap_edge((world_y - cy) * scale + 0.5 * height, key.thickness);
			push_quad(m_vertices_, 0.f, y, static_cast<float>(width), y + thickness, colour);
		});
}

void InfiniteGrid::update(const sf::RenderTarget& target)
{
	const sf::View& view = target.getView();
	if (!(view.getSize().x > 0.f))
	{
		update({ 0u, 0u }, view.getCenter(), 0.f);
		return;
	}
	update(target.getSize(), view.getCenter(), static_cast<float>(target.getSize().x) / view.getSize().x, view.getRotation().asDegrees());
}

void InfiniteGrid::draw(sf::RenderTarget& target) const
{
	if (m_vertices_.empty())
		return;

	const sf::View saved = target.getView();
	target.setView(m_pixel_view_);
	target.draw(m_vertices_.data(), m_vertices_.size(), sf::PrimitiveType::Triangles);
	target.setView(saved);
}


void draw_grid_ui()
{
	using S = InfiniteGridSettings;
	ImGui::SeparatorText("Grid");

	ImGui::Checkbox("Show grid", &S::enabled);
	ImGui::BeginDisabled(!S::enabled);
	ImGui::SliderInt("Levels", &S::levels, 1, grid_levels::k_max_levels);
	ImGui::SliderInt("Subdivision", &S::subdivision, 2, 8);
	ImGui::SliderFloat("Fine spacing (px)", &S::fine_px, 6.f, 80.f);
	ImGui::SliderFloat("Minor opacity", &S::minor_alpha, 0.f, 1.f);
	ImGui::SliderFloat("Major opacity", &S::major_alpha, 0.f, 1.f);
	ImGui::SliderInt("Line width (px)", &S::line_px, 1, 4);
	ImGui::SliderInt("Max depth (-1 = unlimited)", &S::max_depth, -1, 12);
	ImGui::SliderFloat("Fade out below zoom", &S::fade_start_zoom, 0.001f, 4.f, "%.3f", ImGuiSliderFlags_Logarithmic);
	ImGui::SliderFloat("Gone below zoom", &S::fade_end_zoom, 0.0005f, 2.f, "%.4f", ImGuiSliderFlags_Logarithmic);
	ImGui::EndDisabled();
}