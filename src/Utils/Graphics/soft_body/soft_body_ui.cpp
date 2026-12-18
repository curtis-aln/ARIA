#include "soft_body_ui.h"

#include <imgui.h>

#include "soft_body_settings.h"

namespace
{
	void slider(const char* label, float* value, const float low, const float high, const char* tooltip)
	{
		ImGui::SliderFloat(label, value, low, high);
		ImGui::SetItemTooltip("%s", tooltip);
	}

	void draw_detail_controls()
	{
		using S = SoftBodySettings;
		ImGui::SeparatorText("Detail");
		slider("Fade start (px)", &S::fade_start_px, 0.f, 40.f, "Cells smaller than this on screen are not deformed at all.");
		slider("Fade full (px)", &S::fade_full_px, 1.f, 80.f, "Cells at least this large on screen get the full effect. In between it fades in.");
	}

	void draw_stretch_controls()
	{
		using S = SoftBodySettings;
		ImGui::SeparatorText("Stretch");
		slider("Max stretch", &S::max_stretch, 0.f, 1.f, "How much a fast cell stretches along its direction of travel.");
		slider("Starts at speed", &S::stretch_speed_min, 0.f, 2.f, "Speed (in radii per tick) where stretching begins.");
		slider("Full at speed", &S::stretch_speed_full, 0.001f, 2.f, "Speed (in radii per tick) where stretching is at its maximum. Also scales the jelly kick.");
		slider("Volume preservation", &S::volume_preservation, 0.f, 1.f, "1 keeps the cell's area constant: stretched cells get thinner. 0 only lengthens them.");
		slider("Rim slide", &S::rim_slide_scale, 0.f, 1.f, "How far the membrane trails behind a moving cell. 1 is the old look.");
		ImGui::TextDisabled("Fastest: %.4f  Stretched: %zu", SoftBodyStats::fastest_speed_ratio, SoftBodyStats::stretched_cells);
		ImGui::SetItemTooltip("Fastest speed/radius currently on screen. Use it to set the two speeds above.");
	}

	void draw_jelly_controls()
	{
		using S = SoftBodySettings;
		ImGui::SeparatorText("Jelly");
		slider("Impulse", &S::jelly_impulse, 0.f, 10.f, "How hard the interior is kicked when the cell's velocity changes. 0 turns jelly off.");
		slider("Spring", &S::jelly_spring, 10.f, 400.f, "How quickly the interior is pulled back. Higher is stiffer and faster.");
		slider("Damping", &S::jelly_damping, 0.f, 40.f, "How fast the wobble dies out. Lower values overshoot and wobble longer.");
		slider("Max lag", &S::jelly_max_lag, 0.f, 0.6f, "Upper limit of the deformation from jelly, in radii.");
		slider("Interior shift", &S::interior_shift, 0.f, 1.f, "How far the glow and absorption slide against the membrane while lagging.");
		slider("InitialMass effect", &S::mass_exponent, 0.f, 2.f, "0: all cells react alike. Higher: big cells react slower than small ones.");
	}

	void draw_contact_controls()
	{
		using S = SoftBodySettings;
		ImGui::SeparatorText("Contact squish");
		ImGui::Checkbox("Squish touching cells", &S::contact_squish_enabled);
		ImGui::SetItemTooltip("Touching cells press flat against each other instead of overlapping.");
		slider("Squish from (px)", &S::contact_min_px, 10.f, 80.f, "Only cells larger than this on screen squish.");
		slider("Gap (skin)", &S::contact_skin, -0.1f, 0.2f, "Gap left between pressed faces. Positive also squishes cells that only almost touch.");
		slider("Max flatten", &S::max_flatten, 0.f, 0.6f, "Maximum flattening of a cell, as a fraction of its radius.");
		slider("Side bulge", &S::side_bulge, 0.f, 1.f, "How much a pressed cell bulges out to the sides.");
		slider("Corner smoothing", &S::corner_smoothing, 0.f, 0.3f, "Rounds the corners where two flat faces meet.");
		slider("Pressure tint", &S::pressure_tint, 0.f, 2.f, "Extra light and absorption along pressed edges.");
		ImGui::SliderInt("Max squished cells", &S::max_squished_cells, 0, 5000);
		ImGui::SetItemTooltip("Cap on how many cells squish at once. Lower it if dense clumps are slow.");
		ImGui::TextDisabled("Squished now: %zu", SoftBodyStats::squished_cells);
	}

	void draw_performance_controls()
	{
		using S = SoftBodySettings;
		ImGui::SeparatorText("Performance");
		ImGui::Checkbox("Budget governor", &S::budget_governor_enabled);
		ImGui::SetItemTooltip("Reduces the squish work automatically when drawing cells gets slower than the budget.");
		slider("Budget (ms)", &S::frame_budget_ms, 0.5f, 10.f, "Time allowed for drawing all cells each frame (CPU side).");
		ImGui::TextDisabled("Draw time: %.2f ms  Quality: %.2f", SoftBodyStats::smoothed_frame_ms, S::quality);
	}
}

void draw_soft_body_ui()
{
	ImGui::Checkbox("Soft bodies", &SoftBodySettings::enabled);
	ImGui::SetItemTooltip("Master switch. Off draws plain circles exactly as before.");

	draw_detail_controls();
	draw_stretch_controls();
	draw_jelly_controls();
	draw_contact_controls();
	draw_performance_controls();
}