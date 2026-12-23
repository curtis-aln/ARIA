#include "env_overlay.h"
#include "env_types.h"
#include <Utils/Graphics/camera/camera.hpp>
#include <simulation/context/sim_snapshot.h>
#include <imgui.h>
#include <algorithm>
#include <cmath>

namespace
{
	constexpr int k_segments = 48;
	constexpr float k_two_pi = 6.2831853f;

	bool to_screen(Camera& camera, const sf::Vector2f world, ImVec2& out)
	{
		const auto p = camera.world_to_pixel(world);
		if (!p)
			return false;
		out = { p->x, p->y };
		return true;
	}

	sf::Vector2f on_circle(const sf::Vector2f c, const float r, const float a) { return c + sf::Vector2f{ std::cos(a), std::sin(a) } * r; }

	bool ring(Camera& camera, const sf::Vector2f c, const float r, ImVec2(&pts)[k_segments])
	{
		for (int i = 0; i < k_segments; ++i)
			if (!to_screen(camera, on_circle(c, r, k_two_pi * i / k_segments), pts[i]))
				return false;
		return true;
	}

	void draw_zone(Camera& camera, const EnvZone& z, const bool selected)
	{
		const EnvTypeInfo& info = env_info(z.type);
		const int alpha = z.enabled ? 255 : 90;
		ImDrawList* dl = ImGui::GetBackgroundDrawList();
		ImVec2 pts[k_segments], centre;
		if (!ring(camera, z.pos, z.radius, pts) || !to_screen(camera, z.pos, centre))
			return;

		dl->AddConvexPolyFilled(pts, k_segments, IM_COL32(info.r, info.g, info.b, alpha / 10));
		dl->AddPolyline(pts, k_segments, IM_COL32(info.r, info.g, info.b, alpha * 3 / 4), ImDrawFlags_Closed, selected ? 3.f : 1.5f);

		if (z.type == EnvType::BlackHole && ring(camera, z.pos, z.radius * z.params[0], pts))
			dl->AddConvexPolyFilled(pts, k_segments, IM_COL32(0, 0, 0, alpha));

		// moving dots: inward for black holes, outward for white holes, circling otherwise
		const float t = z.enabled ? static_cast<float>(ImGui::GetTime()) : 0.f;
		for (int i = 0; i < 10; ++i)
		{
			const float phase = std::fmod(t * 0.25f + i * 0.1f, 1.f);
			float frac = 0.3f + 0.6f * ((i * 7) % 10) / 10.f;
			float a = k_two_pi * i / 10.f;
			if (z.type == EnvType::BlackHole) { frac = 1.f - phase; a += phase * 3.f; }
			else if (z.type == EnvType::WhiteHole) frac = phase;
			else if (z.type == EnvType::Vortex)    a += t;
			else                                   a += t * 0.15f;
			ImVec2 dot;
			if (to_screen(camera, on_circle(z.pos, z.radius * frac, a), dot))
				dl->AddCircleFilled(dot, 2.f, IM_COL32(info.r, info.g, info.b, alpha));
		}

		dl->AddCircleFilled(centre, selected ? 6.f : 4.f, IM_COL32(info.r, info.g, info.b, alpha));
		dl->AddText({ centre.x + 8.f, centre.y - 6.f }, IM_COL32(255, 255, 255, alpha * 2 / 3), info.name);
	}
}

void draw_environment_overlay(const SimSnapshot& snap, Camera& camera, UiContext& ctx)
{
	static int drag = 0;          // 0 none, 1 move, 2 resize
	static EnvZone grabbed;

	ImGuiIO& io = ImGui::GetIO();
	EnvUi::wants_mouse = false;
	if (!EnvUi::show && EnvUi::place_type < 0)
	{
		drag = 0;
		return;
	}

	if (EnvUi::show)
		for (uint32_t i = 0; i < snap.env.count; ++i)
			draw_zone(camera, snap.env.zones[i], snap.env.zones[i].id == EnvUi::selected);

	const sf::Vector2f mouse = camera.window_pos_to_world_pos(sf::Vector2f{ io.MousePos.x, io.MousePos.y });
	const bool free = !io.WantCaptureMouse;

	if (EnvUi::place_type >= 0)
	{
		if (!free)
			return;
		EnvUi::wants_mouse = true;
		const EnvZone preview = make_zone(static_cast<EnvType>(EnvUi::place_type), mouse);
		draw_zone(camera, preview, false);
		if (ImGui::IsMouseClicked(ImGuiMouseButton_Left))
		{
			env_send(ctx, CommandType::AddZone, preview);
			EnvUi::place_type = -1;
		}
		return;
	}

	if (drag != 0)
	{
		EnvUi::wants_mouse = true;
		if (!ImGui::IsMouseDown(ImGuiMouseButton_Left))
		{
			drag = 0;
			return;
		}
		if (drag == 1)
			grabbed.pos = mouse;
		else
			grabbed.radius = std::max(100.f, (mouse - grabbed.pos).length());
		env_send(ctx, CommandType::UpdateZone, grabbed);
		return;
	}

	if (!free)
		return;

	// centre handle moves, the ring resizes; compared in pixels so it works at any zoom
	for (int i = static_cast<int>(snap.env.count) - 1; i >= 0; --i)
	{
		const EnvZone& z = snap.env.zones[i];
		const auto near_mouse = [&](const sf::Vector2f world, const float pixels)
			{
				ImVec2 p;
				if (!to_screen(camera, world, p))
					return false;
				const float dx = p.x - io.MousePos.x, dy = p.y - io.MousePos.y;
				return dx * dx + dy * dy < pixels * pixels;
			};
		const sf::Vector2f d = mouse - z.pos;
		const float len = d.length();

		const int hit = near_mouse(z.pos, 14.f) ? 1 : (len > 1.f && near_mouse(z.pos + d * (z.radius / len), 9.f)) ? 2 : 0;
		if (hit == 0)
			continue;

		EnvUi::wants_mouse = true;
		ImGui::SetMouseCursor(hit == 1 ? ImGuiMouseCursor_ResizeAll : ImGuiMouseCursor_ResizeEW);
		if (ImGui::IsMouseClicked(ImGuiMouseButton_Left))
		{
			EnvUi::selected = z.id;
			drag = hit;
			grabbed = z;
		}
		return;
	}
}