#include "microscope_ui.h"

#include <algorithm>
#include <cstdint>
#include <imgui.h>

#include "../hud/hud_settings.h"

void draw_microscope_hud_ui()
{
	using S = MicroscopeHudSettings;
	ImGui::SeparatorText("Microscope HUD");

	ImGui::Checkbox("Show HUD", &S::enabled);
	ImGui::BeginDisabled(!S::enabled);

	ImGui::Checkbox("Scale bar", &S::show_scale_bar);
	ImGui::Checkbox("Magnification", &S::show_magnification);

	ImGui::SliderFloat("World units per um", &S::units_per_um, 0.1f, 1000.f, "%.2f", ImGuiSliderFlags_Logarithmic);
	ImGui::SliderFloat("Pixel pitch (um)", &S::pixel_pitch_um, 50.f, 500.f, "%.0f");
	ImGui::SliderFloat("Bar min width (px)", &S::bar_min_px, 30.f, 300.f, "%.0f");
	ImGui::SliderFloat("Bar max width (px)", &S::bar_max_px, 60.f, 750.f, "%.0f");
	ImGui::Combo("Corner", &S::corner, "Top left\0Top right\0Bottom left\0Bottom right\0");
	ImGui::SliderFloat("Margin (px)", &S::margin_px, 0.f, 100.f, "%.0f");

	ImGui::Checkbox("Use micro sign", &S::use_micro_sign);

	float rgba[4] = { S::color.r / 255.f, S::color.g / 255.f, S::color.b / 255.f, S::color.a / 255.f };
	if (ImGui::ColorEdit4("HUD colour", rgba))
	{
		const auto to_byte = [](const float v) { return static_cast<std::uint8_t>(std::clamp(v, 0.f, 1.f) * 255.f + 0.5f); };
		S::color = sf::Color(to_byte(rgba[0]), to_byte(rgba[1]), to_byte(rgba[2]), to_byte(rgba[3]));
	}

	ImGui::EndDisabled();
}