#pragma once

#include <Utils/Graphics/microscope/lens/lens_settings.h>

// Call from inside any tab's draw()
inline void draw_lens_ui()
{
	using S = LensSettings;

	const auto tip = [](const char* text)
		{
			if (ImGui::IsItemHovered())
				ImGui::SetTooltip("%s", text);
		};

	ImGui::SeparatorText("Lens");
	ImGui::Checkbox("Lens effects", &S::enabled);
	tip("Master switch. Off = the image is exactly what it was before these effects existed.");

	ImGui::BeginDisabled(!S::enabled);

	if (ImGui::SmallButton("Subtle"))
		S::reset();
	tip("The default look. Barely noticeable on a still frame.");
	ImGui::SameLine();
	if (ImGui::SmallButton("Pronounced"))
	{
		S::set(5.f, 0.15f, 0.03f, 0.12f, 2.f);
		S::set_focus(true, true, 0.7f, 1.8f, 0.5f, 1.0f);

		S::world_blur = true;
		S::world_blur_strength = 1.5f;
	}
	tip("An old, slightly worn lens with a shallow depth of field. Good for checking what each effect does.");
	ImGui::SameLine();
	if (ImGui::SmallButton("All off"))
	{
		S::set(0.f, 0.f, 0.f, 0.f, S::grain_size_px);
		S::depth_of_field = false;
		S::focus_pull = false;
		S::world_blur = false;
	}
	tip("Zero every strength and turn the focus effects off, keeping the switch on.");

	ImGui::SeparatorText("Chromatic aberration");
	ImGui::SliderFloat("Colour fringe (px)", &S::chromatic_px, 0.f, 8.f, "%.1f");
	tip("Red and blue are pushed apart toward the edges. Zero on the centre line, this many pixels at the corners.");

	ImGui::SeparatorText("Illumination");
	ImGui::SliderFloat("Uneven lighting", &S::illum_gradient, 0.f, 0.3f, "%.3f");
	tip("One side of the field is dimmer than the other, and the bright side slowly rotates around the screen.");
	ImGui::SliderFloat("Brightness drift", &S::illum_breathing, 0.f, 0.05f, "%.3f");
	tip("The whole image slowly brightens and dims, like a lamp that is not perfectly steady.");

	ImGui::SeparatorText("Film grain");
	ImGui::SliderFloat("Grain", &S::grain, 0.f, 0.3f, "%.3f");
	tip("Per-frame sensor noise. Stronger in dark areas, fades out in bright ones.");
	ImGui::BeginDisabled(S::grain <= 0.f);
	ImGui::SliderFloat("Grain size (px)", &S::grain_size_px, 1.f, 4.f, "%.1f");
	ImGui::EndDisabled();

	ImGui::SeparatorText("Depth of field");
	ImGui::Checkbox("Defocus backdrop layers", &S::depth_of_field);
	tip("Layers behind or in front of the focus plane go soft; the layer at the focus plane is sharp.\nOff = each sprite keeps a fixed look.");
	ImGui::BeginDisabled(!S::depth_of_field);
	ImGui::SliderFloat("Focus depth range", &S::dof_width, 0.2f, 3.f, "%.2f");
	tip("How far from the focus plane a layer can be before it is fully out of focus.\nSmall = shallow focus, big = almost everything stays sharp.");
	ImGui::SliderFloat("Bokeh growth", &S::bokeh_growth, 0.f, 2.f, "%.2f");
	tip("Sprites that are more out of focus than usual grow bigger and fainter, like real out-of-focus highlights.");
	ImGui::EndDisabled();

	ImGui::Checkbox("Blur the world too", &S::world_blur);
	tip("A focus pull also blurs cells and food, not just the backdrop. Off = only the backdrop reacts.");
	ImGui::BeginDisabled(!S::world_blur);
	ImGui::SliderFloat("World blur", &S::world_blur_strength, 0.f, 2.f, "%.2f");
	tip("How strongly the whole image softens while the focus is thrown off.\nHow far the focus has to be thrown is set by Focus depth range (smaller = blurrier sooner).");
	ImGui::EndDisabled();

	ImGui::SeparatorText("Focus pull");
	ImGui::Checkbox("Focus drifts when zooming", &S::focus_pull);
	tip("Zooming throws the focus off, then it settles back, so layers briefly drift out of and back into focus.");
	ImGui::BeginDisabled(!S::focus_pull);
	ImGui::SliderFloat("Pull strength", &S::focus_kick, 0.f, 3.f, "%.2f");
	tip("How hard a zoom throws the focus off. Raise it if the effect is too subtle to notice.");
	ImGui::SliderFloat("Settle time (s)", &S::focus_settle_s, 0.05f, 2.f, "%.2f");
	tip("How long the focus takes to return after you stop zooming.");
	ImGui::EndDisabled();
	if (S::focus_pull && !S::depth_of_field)
		ImGui::TextDisabled("Focus pull only shows when depth of field is on.");

	ImGui::Spacing();
	if (ImGui::SmallButton("Reset lens settings"))
		S::reset();

	ImGui::EndDisabled();
}