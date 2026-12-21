#include "organism_overlay.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <deque>
#include <numeric>
#include <unordered_map>
#include <vector>

#include <imgui.h>
#include <simulation/context/sim_snapshot.h>

#include "../camera/camera.hpp"

namespace
{
	using S = OrganismOverlaySettings;

	constexpr int   k_points = 24;
	constexpr int   k_trail_max = 400;
	constexpr float k_min_detail_px = 6.f;   // screen radius under which numbers and arrows are hidden

	// history, sampled once per sim iteration
	struct Rest { float length = 0.f, change = 0.f; };
	std::unordered_map<uint32_t, Rest> g_rest;    // by tendon id
	std::deque<sf::Vector2f>           g_trail;   // world positions of the centre of mass
	std::vector<uint32_t>              g_ids;     // cells of the organism the history belongs to
	long long                          g_iteration = -1;


	void record(const ProtozoaTracker& t, const long long iteration)
	{
		const bool same = std::any_of(t.cells.begin(), t.cells.end(),
			[](const Cell& c) { return std::find(g_ids.begin(), g_ids.end(), c.id_) != g_ids.end(); });
		if (!same)
		{
			g_rest.clear();
			g_trail.clear();
			g_iteration = -1;
		}
		g_ids.clear();
		for (const Cell& c : t.cells)
			g_ids.push_back(c.id_);

		if (iteration == g_iteration)
			return;
		g_iteration = iteration;

		g_trail.push_back(t.position);
		if (g_trail.size() > k_trail_max)
			g_trail.pop_front();

		for (const Tendon& s : t.springs)
		{
			const auto it = g_rest.find(s.id_);
			if (it == g_rest.end())
				g_rest[s.id_] = { s.rest_length, 0.f };
			else
				it->second = { s.rest_length, s.rest_length - it->second.length };
		}
	}

	ImVec2 iv(const sf::Vector2f v) { return { v.x, v.y }; }

	void line(ImDrawList* dl, const Camera& cam, const sf::Vector2f a, const sf::Vector2f b, const ImU32 col, const float width = 1.5f)
	{
		const auto pa = cam.world_to_pixel(a), pb = cam.world_to_pixel(b);
		if (pa && pb)
			dl->AddLine(iv(*pa), iv(*pb), col, width);
	}

	void arrow(ImDrawList* dl, const Camera& cam, const sf::Vector2f from, const sf::Vector2f vec, const ImU32 col, const float width)
	{
		const auto a = cam.world_to_pixel(from), b = cam.world_to_pixel(from + vec);
		if (!a || !b)
			return;
		const sf::Vector2f d = *b - *a;
		const float len = d.length();
		if (len < 3.f)
			return;
		const sf::Vector2f u = d / len, n{ -u.y, u.x };
		const float head = std::min(8.f, len * 0.5f);
		dl->AddLine(iv(*a), iv(*b - u * head), col, width);
		dl->AddTriangleFilled(iv(*b), iv(*b - u * head + n * (head * 0.5f)), iv(*b - u * head - n * (head * 0.5f)), col);
	}

	// A world circle as it appears on screen (an ellipse when tilted). False if partly behind the eye.
	bool circle(const Camera& cam, const sf::Vector2f c, const float r, ImVec2(&out)[k_points])
	{
		for (int i = 0; i < k_points; ++i)
		{
			const float a = 6.2831853f * static_cast<float>(i) / k_points;
			const auto p = cam.world_to_pixel(c + sf::Vector2f{ std::cos(a), std::sin(a) } * r);
			if (!p)
				return false;
			out[i] = iv(*p);
		}
		return true;
	}

	// green -> yellow -> red
	ImU32 load_colour(const float v)
	{
		const float t = std::clamp(v, 0.f, 1.f);
		return IM_COL32(static_cast<int>(80 + 175 * std::min(t * 2.f, 1.f)),
			static_cast<int>(220 - 160 * std::max(t * 2.f - 1.f, 0.f)), 90, 230);
	}

	float segment_distance(const sf::Vector2f p, const sf::Vector2f a, const sf::Vector2f b)
	{
		const sf::Vector2f ab = b - a;
		const float len = ab.lengthSquared();
		const float t = len > 0.f ? std::clamp((p - a).dot(ab) / len, 0.f, 1.f) : 0.f;
		return (p - a - ab * t).length();
	}
}

// Click a cell to focus it, and mark the focused cell
void draw_focus(const ProtozoaTracker& t, const Camera& camera)
{
	const bool clicked = !ImGui::GetIO().WantCaptureMouse && ImGui::IsMouseClicked(ImGuiMouseButton_Left);
	const sf::Vector2f mouse = camera.get_world_mouse_pos();
	if (clicked)
		for (size_t i = 0; i < t.cells.size(); ++i)
			if ((mouse - t.bodies[i].get_pos()).length() < t.bodies[i].get_radius())
				S::focus_cell = static_cast<int>(t.cells[i].id_);

	for (size_t i = 0; i < t.cells.size(); ++i)
	{
		const int id = static_cast<int>(t.cells[i].id_);
		ImVec2 pts[k_points];
		if (id != S::focus_cell || !circle(camera, t.bodies[i].get_pos(), t.bodies[i].get_radius() * 1.25f, pts))
			continue;

		ImDrawList* dl = ImGui::GetBackgroundDrawList();
		dl->AddPolyline(pts, k_points, IM_COL32(0, 0, 0, 180), ImDrawFlags_Closed, 5.f);
		dl->AddPolyline(pts, k_points, IM_COL32(255, 220, 90, 255), ImDrawFlags_Closed, 2.5f);

		const auto number = std::count_if(t.cells.begin(), t.cells.end(),
			[id](const Cell& c) { return static_cast<int>(c.id_) < id; });
		char text[16];
		std::snprintf(text, sizeof text, "Cell %d", static_cast<int>(number));
		float top = pts[0].y, x = 0.f;
		for (const ImVec2& p : pts)
		{
			top = std::min(top, p.y);
			x += p.x / k_points;
		}
		dl->AddText({ x - ImGui::CalcTextSize(text).x * 0.5f, top - 20.f }, IM_COL32(255, 220, 90, 255), text);
	}
}

void draw_organism_overlay(const SimSnapshot& snap, const Camera& camera)
{
	const ProtozoaTracker& t = snap.protozoa_tracker;
	if (!t.is_active || t.cells.empty() || t.cells.size() != t.bodies.size())
		return;
	draw_focus(t, camera);
	if (!snap.world_toggles.debug_mode)
		return;

	record(t, static_cast<long long>(snap.world_stats.iterations_));
	ImDrawList* dl = ImGui::GetBackgroundDrawList();
	const int count = static_cast<int>(t.cells.size());

	const auto index_of = [&](const uint32_t id)
		{
			for (int i = 0; i < count; ++i)
				if (t.cells[i].id_ == id)
					return i;
			return -1;
		};

	const bool mouse_free = !ImGui::GetIO().WantCaptureMouse;
	const sf::Vector2f mouse_world = camera.get_world_mouse_pos();
	const sf::Vector2f mouse_px{ ImGui::GetIO().MousePos.x, ImGui::GetIO().MousePos.y };
	int hover_cell = -1;
	const Tendon* hover_tendon = nullptr;
	if (S::hover && mouse_free)
		for (int i = 0; i < count; ++i)
			if ((mouse_world - t.bodies[i].get_pos()).length() < t.bodies[i].get_radius())
				hover_cell = i;

	if (S::trail)
		for (size_t i = 1; i < g_trail.size(); ++i)
			line(dl, camera, g_trail[i - 1], g_trail[i],
				IM_COL32(120, 200, 255, static_cast<int>(20 + 200 * i / g_trail.size())), 2.f);

	// ── tendons ──
	for (const Tendon& s : t.springs)
	{
		const int ia = index_of(s.cell_A_id), ib = index_of(s.cell_B_id);
		if (ia < 0 || ib < 0)
			continue;
		const sf::Vector2f a = t.bodies[ia].get_pos(), b = t.bodies[ib].get_pos();
		const float len = (b - a).length();
		if (len < 1e-3f)
			continue;
		const sf::Vector2f u = (b - a) / len, n{ -u.y, u.x };
		const sf::Vector2f mid = (a + b) * 0.5f;
		const float tick = std::min(t.bodies[ia].get_radius(), t.bodies[ib].get_radius()) * 0.35f;

		if (S::hover && mouse_free && hover_cell < 0)
		{
			const auto pa = camera.world_to_pixel(a), pb = camera.world_to_pixel(b);
			if (pa && pb && segment_distance(mouse_px, *pa, *pb) < 6.f)
				hover_tendon = &s;
		}

		if (S::tendons)
		{
			const ImU32 col = S::tendon_colour == 1 ? load_colour(s.stress)
				: S::tendon_colour == 2 ? load_colour(s.strain) : IM_COL32(230, 230, 240, 200);
			// stretched tendons are drawn thicker than compressed ones
			line(dl, camera, a, b, col, hover_tendon == &s ? 5.f : s.spring_force > 0.f ? 3.f : 1.5f);
		}
		if (S::rest_length)
			for (const float side : { -0.5f, 0.5f })
			{
				const sf::Vector2f end = mid + u * (s.rest_length * side);
				line(dl, camera, end - n * tick, end + n * tick, IM_COL32(255, 255, 255, 170));
			}
		if (S::drive)
		{
			const auto it = g_rest.find(s.id_);
			if (it != g_rest.end() && std::abs(it->second.change) > 0.01f)
			{
				const bool shortening = it->second.change < 0.f;
				const ImU32 col = shortening ? IM_COL32(255, 140, 60, 240) : IM_COL32(90, 170, 255, 240);
				for (const float side : { -1.f, 1.f })
				{
					const sf::Vector2f dir = u * (shortening ? -side : side);   // points the way the end is moving
					const sf::Vector2f tip = mid + u * (side * tick * 1.2f) + dir * (tick * 0.4f);
					line(dl, camera, tip - dir * tick * 0.6f + n * tick * 0.5f, tip, col, 2.f);
					line(dl, camera, tip - dir * tick * 0.6f - n * tick * 0.5f, tip, col, 2.f);
				}
			}
		}
	}

	// ── cells ──
	std::vector<int> order(count), rank(count);
	std::iota(order.begin(), order.end(), 0);
	std::sort(order.begin(), order.end(), [&](const int a, const int b) { return t.cells[a].id_ < t.cells[b].id_; });
	for (int k = 0; k < count; ++k)
		rank[order[k]] = k;   // same numbering as the Organism tab

	for (int i = 0; i < count; ++i)
	{
		const Cell& c = t.cells[i];
		const sf::Vector2f pos = t.bodies[i].get_pos();
		ImVec2 pts[k_points];
		if (!circle(camera, pos, t.bodies[i].get_radius(), pts))
			continue;
		const float screen_r = 0.5f * std::abs(pts[0].x - pts[k_points / 2].x) + 0.5f * std::abs(pts[0].y - pts[k_points / 2].y);
		const bool detail = screen_r >= k_min_detail_px;

		if (S::grip)   // blue = slippery, orange = gripping
		{
			const float g = std::clamp(c.sinwave_current_value_, 0.f, 1.f);
			dl->AddConvexPolyFilled(pts, k_points, IM_COL32(static_cast<int>(60 + 195 * g), 150,
				static_cast<int>(255 - 195 * g), static_cast<int>(40 + 90 * g)));
		}
		if (S::cells || hover_cell == i)
			dl->AddPolyline(pts, k_points, IM_COL32(255, 255, 255, hover_cell == i ? 255 : 150),
				ImDrawFlags_Closed, hover_cell == i ? 3.f : 1.f);

		const auto p = camera.world_to_pixel(pos);
		if (!p || !detail)
			continue;
		dl->AddCircleFilled(iv(*p), 2.f, IM_COL32(255, 255, 255, 220));
		if (S::numbers)
		{
			char text[12];
			std::snprintf(text, sizeof text, "%d", rank[i]);
			dl->AddText({ p->x + 4.f, p->y + 2.f }, IM_COL32(255, 255, 255, 255), text);
		}
		if (S::cell_vel)
		{
			const sf::Vector2f v = t.bodies[i].get_vel() - (S::relative ? t.velocity : sf::Vector2f{});
			arrow(dl, camera, pos, v * S::arrow_scale, IM_COL32(120, 255, 160, 240), 1.5f);
		}
	}

	if (S::nearby)
		for (const ProtozoaTracker::NearbyLink& l : t.nearby)
		{
			if (l.cell >= count)
				continue;
			const ImU32 col = l.own ? IM_COL32(160, 160, 160, 110) : IM_COL32(255, 90, 200, 200);
			line(dl, camera, t.bodies[l.cell].get_pos(), l.pos, col, 1.f);
			ImVec2 pts[k_points];
			if (!l.own && circle(camera, l.pos, l.radius, pts))
				dl->AddPolyline(pts, k_points, col, ImDrawFlags_Closed, 1.f);
		}

	if (snap.cell_toggles.show_bounding_boxes)   // corner brackets (B)
	{
		const sf::Vector2f lo = t.bounds.position, hi = lo + t.bounds.size;
		const float l = 0.2f * std::min(t.bounds.size.x, t.bounds.size.y);
		for (const float x : { lo.x, hi.x })
			for (const float y : { lo.y, hi.y })
			{
				line(dl, camera, { x, y }, { x + (x == lo.x ? l : -l), y }, IM_COL32(255, 220, 90, 230), 2.f);
				line(dl, camera, { x, y }, { x, y + (y == lo.y ? l : -l) }, IM_COL32(255, 220, 90, 230), 2.f);
			}
	}

	if (S::org_vel)
		arrow(dl, camera, t.position, t.velocity * S::arrow_scale, IM_COL32(255, 220, 90, 255), 3.f);
	if (S::centre)
		if (const auto p = camera.world_to_pixel(t.position))
		{
			dl->AddLine({ p->x - 8.f, p->y }, { p->x + 8.f, p->y }, IM_COL32(255, 220, 90, 255), 2.f);
			dl->AddLine({ p->x, p->y - 8.f }, { p->x, p->y + 8.f }, IM_COL32(255, 220, 90, 255), 2.f);
		}

	if (hover_cell >= 0)
	{
		const Cell& c = t.cells[hover_cell];
		ImGui::SetTooltip("Cell %d\nGrip %.2f\nSpeed %.3f\nEnergy %.0f%%", rank[hover_cell], c.sinwave_current_value_,
			t.bodies[hover_cell].get_vel().length(), 100.f * c.energy_fraction());
	}
	else if (hover_tendon)
		ImGui::SetTooltip("Tendon\nStress %.2f   Strain %.2f\nLength %.0f (rest %.0f)", hover_tendon->stress,
			hover_tendon->strain, hover_tendon->current_length, hover_tendon->rest_length);
}

void draw_organism_overlay_ui()
{
	ImGui::SeparatorText("Structure");
	ImGui::Checkbox("Cell outlines", &S::cells);
	ImGui::Checkbox("Cell numbers", &S::numbers);
	ImGui::Checkbox("Tendons", &S::tendons);
	ImGui::Combo("Tendon colour", &S::tendon_colour, "Plain\0Stress\0Strain\0");
	ImGui::Checkbox("Rest length", &S::rest_length);
	ImGui::Checkbox("Centre of mass", &S::centre);
	ImGui::Checkbox("Nearby bodies", &S::nearby);
	ImGui::Checkbox("Hover details", &S::hover);

	ImGui::SeparatorText("Movement");
	ImGui::Checkbox("Grip", &S::grip);
	ImGui::Checkbox("Tendon drive", &S::drive);
	ImGui::Checkbox("Cell velocity", &S::cell_vel);
	ImGui::Checkbox("Relative to organism", &S::relative);
	ImGui::Checkbox("Organism velocity", &S::org_vel);
	ImGui::Checkbox("Trail", &S::trail);
	ImGui::SliderFloat("Arrow scale", &S::arrow_scale, 1.f, 200.f, "%.0f", ImGuiSliderFlags_Logarithmic);
}