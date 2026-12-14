#pragma once

#include "../../../../Utils/Graphics/microscope/backdrop/backdrop_settings.h"


inline void draw_backdrop_ui()
{
	using S = BackdropSettings;
	ImGui::SeparatorText("Depth backdrop");

	ImGui::Checkbox("Enabled##backdrop", &S::enabled);
	ImGui::SetItemTooltip("Parallax layers of drifting microscopic debris behind the world.");

	ImGui::BeginDisabled(!S::enabled);
	ImGui::Checkbox("Foreground##backdrop", &S::foreground);
	ImGui::SetItemTooltip("Very faint, out of focus particles that pass in front of the world.");
	ImGui::SameLine();
	ImGui::Checkbox("Animate##backdrop", &S::animate);
	ImGui::SetItemTooltip("Drift, wander, breathing and the slow colour tide. Off freezes the backdrop.");

	ImGui::SetNextItemWidth(-1.f);
	ImGui::SliderFloat("##backdrop_intensity", &S::intensity, 0.f, 2.5f, "Intensity %.2f");
	ImGui::SetNextItemWidth(-1.f);
	ImGui::SliderFloat("##backdrop_density", &S::density, 0.25f, 2.f, "Density %.2f");
	ImGui::SetNextItemWidth(-1.f);
	ImGui::SliderFloat("##backdrop_drift", &S::drift_speed, 0.f, 3.f, "Drift speed %.2f");
	ImGui::SetNextItemWidth(-1.f);
	ImGui::SliderFloat("##backdrop_parallax", &S::parallax, 0.f, 1.2f, "Parallax %.2f");
	ImGui::SetItemTooltip("How much slower the far layers pan than the world. 0 makes the backdrop flat.");
	ImGui::EndDisabled();
}