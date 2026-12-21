#pragma once
// Physics readout shared by the food and cell matter views.
#include "organism_ui.h"
#include <entities/body/body.h>

inline void draw_body_section(const Body& body)
{
	using namespace org_ui;
	const sf::Vector2f pos = body.get_pos(), vel = body.get_vel(), acc = body.get_acc();
	const float speed = std::sqrt(vel.x * vel.x + vel.y * vel.y);

	row("Position", "%.1f, %.1f", pos.x, pos.y);
	row("Velocity", "%.3f, %.3f", vel.x, vel.y);
	row("Acceleration", "%.3f, %.3f", acc.x, acc.y);
	row("Speed", "%.3f", speed);
	row("Mass", "%.2f", body.get_mass());
	row("Inverse mass", "%.5f", body.inv_mass());
	row("Radius", "%.1f", body.get_radius());
	row("Impulse", "%.3f", body.impulse_);
	row("Nearby", "%d / %d", static_cast<int>(body.nearby_ids_size_), static_cast<int>(Body::max_nearby));
	row("Body id", "%u", body.id_);

	constexpr float r = 30.f;
	const ImVec2 p = ImGui::GetCursorScreenPos();
	ImGui::Dummy({ r * 2.f, r * 2.f });
	draw_compass(ImGui::GetWindowDrawList(), { p.x + r, p.y + r }, r, vel.x, vel.y, speed);
}