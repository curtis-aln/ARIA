#include "soft_body_ui.h"

#include <imgui.h>

#include "soft_body_settings.h"

namespace
{
	void draw_stretch_controls()
	{
		using S = SoftBodySettings;
		ImGui::SliderFloat("Max stretch", &S::max_stretch, 0.f, 1.f);
		ImGui::SliderFloat("Stretch starts (speed/radius)", &S::stretch_speed_min, 0.f, 2.f);
		ImGui::SliderFloat("Stretch full (speed/radius)", &S::stretch_speed_full, 0.001f, 2.f);
		ImGui::SliderFloat("Volume preservation", &S::volume_preservation, 0.f, 1.f);
		ImGui::SliderFloat("Rim slide scale", &S::rim_slide_scale, 0.f, 1.f);
		ImGui::SliderFloat("Fade start (px)", &S::fade_start_px, 0.f, 40.f);
		ImGui::SliderFloat("Fade full (px)", &S::fade_full_px, 1.f, 80.f);
		ImGui::Text("Fastest speed/radius: %.4f, stretched: %zu", SoftBodyStats::fastest_speed_ratio, SoftBodyStats::stretched_cells);
	}

	void draw_jelly_controls()
	{
		using S = SoftBodySettings;
		ImGui::SliderFloat("Jelly impulse", &S::jelly_impulse, 0.f, 10.f);
		ImGui::SliderFloat("Jelly spring", &S::jelly_spring, 10.f, 400.f);
		ImGui::SliderFloat("Jelly damping", &S::jelly_damping, 0.f, 40.f);
		ImGui::SliderFloat("Jelly max lag", &S::jelly_max_lag, 0.f, 0.6f);
		ImGui::SliderFloat("Interior shift", &S::interior_shift, 0.f, 1.f);
		ImGui::SliderFloat("Mass exponent", &S::mass_exponent, 0.f, 2.f);
	}

	void draw_contact_controls()
	{
		using S = SoftBodySettings;
		ImGui::Checkbox("Contact squish", &S::contact_squish_enabled);
		ImGui::SliderFloat("Squish from (px)", &S::contact_min_px, 10.f, 80.f);
		ImGui::SliderFloat("Contact skin", &S::contact_skin, -0.1f, 0.2f);
		ImGui::SliderFloat("Max flatten", &S::max_flatten, 0.f, 0.6f);
		ImGui::SliderFloat("Side bulge", &S::side_bulge, 0.f, 1.f);
		ImGui::SliderFloat("Corner smoothing", &S::corner_smoothing, 0.f, 0.3f);
		ImGui::SliderFloat("Pressure tint", &S::pressure_tint, 0.f, 2.f);
		ImGui::SliderInt("Max squished cells", &S::max_squished_cells, 0, 5000);
		ImGui::Text("Squished cells: %zu", SoftBodyStats::squished_cells);
	}

	void draw_governor_controls()
	{
		using S = SoftBodySettings;
		ImGui::Checkbox("Budget governor", &S::budget_governor_enabled);
		ImGui::SliderFloat("Budget (ms)", &S::frame_budget_ms, 0.5f, 10.f);
		ImGui::Text("render_protozoa: %.2f ms, quality %.2f", SoftBodyStats::smoothed_frame_ms, S::quality);
	}
}

void draw_soft_body_ui()
{
	if (!ImGui::CollapsingHeader("Soft bodies"))
		return;

	ImGui::Checkbox("Enabled##soft_bodies", &SoftBodySettings::enabled);
	draw_stretch_controls();
	draw_jelly_controls();
	draw_contact_controls();
	draw_governor_controls();
}