#include "microscope_ui.h"

#include <imgui.h>

#include "ui_common.h"
#include "../post_fx/post_fx_settings.h"

using microscope_ui::tip;

void draw_post_fx_ui()
{
	using S = PostFxSettings;

	ImGui::SeparatorText("Focus");
	ImGui::Checkbox("Focus (depth of field)", &S::focus_enabled);
	tip("Blurs the edges of the frame, as if only the centre of the specimen were in focus.");
	ImGui::BeginDisabled(!S::focus_enabled);
	ImGui::SliderFloat("Blur strength", &S::focus_strength, 0.f, 2.f);
	tip("How strongly the out-of-focus area is blurred.");
	ImGui::SliderFloat("Sharp radius", &S::focus_radius, 0.f, 0.9f);
	tip("How far from the centre the image stays sharp before the blur begins.");
	ImGui::SliderFloat("Max blur (px)", &S::focus_max_blur_px, 0.f, 20.f);
	tip("Blur radius at the corners, in pixels at 1080p.");
	ImGui::Checkbox("Tie to zoom", &S::focus_tie_zoom);
	tip("Higher magnification gives a shallower depth of field, like a real objective.");
	ImGui::EndDisabled();

	ImGui::SeparatorText("Vignette");
	ImGui::Checkbox("Vignette", &S::vignette_enabled);
	tip("Darkens the corners of the field of view.");
	ImGui::BeginDisabled(!S::vignette_enabled);
	ImGui::SliderFloat("Vignette strength", &S::vignette_strength, 0.f, 1.f);
	ImGui::SliderFloat("Vignette radius", &S::vignette_radius, 0.f, 1.f);
	tip("Distance from the centre where the darkening starts. 1 = the corners.");
	ImGui::SliderFloat("Vignette softness", &S::vignette_softness, 0.05f, 1.f);
	tip("How gradually the darkening fades in.");
	ImGui::EndDisabled();
}