#pragma once

#include <Utils/Graphics/microscope/imaging_fx.h>


inline void draw_imaging_ui()
{
	using S = ImagingSettings;
	namespace d = imaging_defaults;

	const auto tip = [](const char* text)
		{
			if (ImGui::IsItemHovered())
				ImGui::SetTooltip("%s", text);
		};

	const auto to_im = [](const Rgb c) { return ImVec4(c.r, c.g, c.b, 1.f); };

	// A row of little colour chips showing what the active mode maps the image to.
	const auto strip = [&](const char* id, std::initializer_list<Rgb> colours)
		{
			constexpr ImGuiColorEditFlags flags = ImGuiColorEditFlags_NoTooltip | ImGuiColorEditFlags_NoAlpha | ImGuiColorEditFlags_NoPicker;
			ImGui::PushID(id);
			int i = 0;
			for (const Rgb c : colours)
			{
				if (i++ > 0)
					ImGui::SameLine(0.f, 2.f);
				ImGui::PushID(i);
				ImGui::ColorButton("##chip", to_im(c), flags, ImVec2(26.f, 14.f));
				ImGui::PopID();
			}
			ImGui::PopID();
		};

	ImGui::SeparatorText("Imaging");

	int m = static_cast<int>(S::mode);
	if (ImGui::Combo("Contrast method", &m, "Standard\0Darkfield\0Fluorescence\0Phase contrast\0Stained brightfield\0"))
		S::mode = static_cast<ImagingMode>(m);
	tip("How the specimen is lit and imaged. Changing it racks the focus out for a moment, like a turret click.");

	if (S::mode == ImagingMode::Standard)
		return;

	ImGui::PushID(m);

	switch (S::mode)
	{
	case ImagingMode::Darkfield:
	{
		const auto p = imaging_fx::darkfield();
		strip("df", { p.c0, p.c1, p.c2 });
		ImGui::SliderFloat("Edge brightness", &S::df_rim_gain, 0.f, 5.f, "%.2f");
		tip("How much brighter than its surroundings a pixel must be to count as lit from the side.");
		ImGui::SliderFloat("Interior level", &S::df_body_gain, 0.f, 1.f, "%.2f");
		ImGui::SliderFloat("Glow", &S::df_glow_gain, 0.f, 1.f, "%.2f");
		ImGui::SliderFloat("Edge width (px)", &S::df_edge_px, 0.5f, 8.f, "%.1f");
		ImGui::SliderFloat("Keep original colour", &S::df_hue_keep, 0.f, 1.f, "%.2f");
		break;
	}
	case ImagingMode::Fluorescence:
	{
		ImGui::Combo("Filter cube", &S::fl_cube, "DAPI (blue)\0FITC (green)\0TRITC (red)\0Cy5 (magenta)\0Multi-colour\0");
		const auto p = imaging_fx::fluorescence();
		strip("fl", p.multichannel ? std::initializer_list<Rgb>{ p.emit[0], p.emit[1], p.emit[2] } : std::initializer_list<Rgb>{ p.emit[0] });
		ImGui::SliderFloat("Gain", &S::fl_gain, 0.2f, 4.f, "%.2f");
		ImGui::SliderFloat("Contrast curve", &S::fl_gamma, 0.4f, 1.6f, "%.2f");
		tip("Below 1 lifts dim structures, above 1 keeps only the brightest.");
		ImGui::SliderFloat("Shot noise", &S::fl_noise, 0.f, 0.4f, "%.2f");
		ImGui::SliderFloat("Lamp flicker", &S::fl_flicker, 0.f, 0.15f, "%.3f");
		ImGui::SliderFloat("Bleach time (s)", &S::fl_bleach_tau_s, 0.f, 300.f, "%.0f");
		tip("Time constant of photobleaching. 0 turns bleaching off.");
		ImGui::SliderFloat("Bleach floor", &S::fl_bleach_floor, 0.f, 1.f, "%.2f");
		ImGui::ProgressBar(S::exposure_display, ImVec2(-FLT_MIN, 0.f), "exposure");
		if (ImGui::Button("Re-stain sample"))
			S::restain_requested = true;
		tip("Fresh fluorophores: undoes the photobleaching.");
		break;
	}
	case ImagingMode::PhaseContrast:
	{
		const auto p = imaging_fx::phase();
		strip("ph", { { p.grey * p.tint.r, p.grey * p.tint.g, p.grey * p.tint.b }, p.tint });
		ImGui::SliderFloat("Background grey", &S::ph_grey, 0.2f, 0.8f, "%.2f");
		ImGui::SliderFloat("Body darkness", &S::ph_body_gain, 0.f, 2.f, "%.2f");
		ImGui::SliderFloat("Halo", &S::ph_halo_gain, 0.f, 4.f, "%.2f");
		tip("The bright ring around every edge, the signature of phase contrast.");
		ImGui::SliderFloat("Shade-off", &S::ph_shade_gain, 0.f, 2.f, "%.2f");
		ImGui::SliderFloat("Halo inner radius (px)", &S::ph_r_in_px, 0.5f, 10.f, "%.1f");
		ImGui::SliderFloat("Halo outer radius (px)", &S::ph_r_out_px, 1.f, 24.f, "%.1f");
		int pol = S::ph_polarity < 0 ? 1 : 0;
		if (ImGui::Combo("Polarity", &pol, "Positive (dark bodies)\0Negative (bright bodies)\0"))
			S::ph_polarity = pol ? -1 : 1;
		ImGui::Combo("Filter", &S::ph_filter, "None\0Green\0Warm\0");
		break;
	}
	case ImagingMode::StainedBrightfield:
	{
		// Dye cabinet: one bottle per preset, dye A and dye B side by side. Clicking a bottle drops that dye on the slide.
		constexpr ImGuiColorEditFlags flags = ImGuiColorEditFlags_NoTooltip | ImGuiColorEditFlags_NoAlpha | ImGuiColorEditFlags_NoPicker;
		constexpr int n_bottles = 7;   // six presets + Custom
		for (int i = 0; i < n_bottles; ++i)
		{
			const bool custom = i == static_cast<int>(StainPreset::Custom);
			const imaging_mode::Dye dye = custom ? imaging_fx::dye_custom() : imaging_mode::dye_of(static_cast<StainPreset>(i));
			if (i % 4 != 0)
				ImGui::SameLine(0.f, 10.f);

			ImGui::PushID(i);
			ImGui::BeginGroup();
			const bool a = ImGui::ColorButton("##a", to_im(dye.a), flags, ImVec2(20.f, 30.f));
			const ImVec2 lo = ImGui::GetItemRectMin();
			ImGui::SameLine(0.f, 0.f);
			const bool b = ImGui::ColorButton("##b", to_im(dye.b), flags, ImVec2(20.f, 30.f));
			const ImVec2 hi = ImGui::GetItemRectMax();
			ImGui::EndGroup();
			if (S::st_dye == i)
				ImGui::GetWindowDrawList()->AddRect(ImVec2(lo.x - 2.f, lo.y - 2.f), ImVec2(hi.x + 2.f, hi.y + 2.f), IM_COL32(255, 255, 255, 220), 3.f, 0, 2.f);
			if (a || b)
			{
				S::st_dye = i;
				S::apply_dye_requested = true;
			}
			if (ImGui::IsItemHovered())
				ImGui::SetTooltip("%s", dye.name);
			ImGui::PopID();
		}

		if (S::st_dye == static_cast<int>(StainPreset::Custom))
		{
			ImGui::ColorEdit3("Dye A (cores)", S::st_custom_a, ImGuiColorEditFlags_NoInputs);
			ImGui::ColorEdit3("Dye B (bodies)", S::st_custom_b, ImGuiColorEditFlags_NoInputs);
			tip("Colours are what the dye lets through at full density.");
		}

		if (ImGui::Button("Apply dye"))
			S::apply_dye_requested = true;
		ImGui::SameLine();
		if (ImGui::Button("Wash"))
			S::wash_requested = true;
		tip("Wash returns the slide to unstained.");

		ImGui::SliderFloat("Stain strength", &S::st_strength, 0.f, 3.f, "%.2f");
		ImGui::SliderFloat("Vibrance", &S::st_vibrance, 0.5f, 2.f, "%.2f");
		ImGui::SliderFloat("Membrane outline", &S::st_edge_dark, 0.f, 2.f, "%.2f");
		ImGui::SliderFloat("Outline width (px)", &S::st_edge_px, 0.5f, 6.f, "%.1f");
		ImGui::SliderFloat("Stain-in time (s)", &S::st_stain_in_s, 0.2f, 8.f, "%.1f");
		if (ImGui::TreeNode("Brightness bands"))
		{
			ImGui::SliderFloat("Cores from", &S::st_core_lo, 0.f, 1.f, "%.2f");
			ImGui::SliderFloat("Cores to", &S::st_core_hi, 0.f, 1.f, "%.2f");
			ImGui::SliderFloat("Bodies from", &S::st_body_lo, 0.f, 1.f, "%.2f");
			ImGui::SliderFloat("Bodies to", &S::st_body_hi, 0.f, 1.f, "%.2f");
			tip("Which scene brightness takes dye A (bright cores) and dye B (dimmer bodies).");
			ImGui::TreePop();
		}
		break;
	}
	case ImagingMode::Standard:
		break;
	}

	if (ImGui::Button("Reset this mode"))
		S::reset_mode(S::mode);

	ImGui::PopID();
}