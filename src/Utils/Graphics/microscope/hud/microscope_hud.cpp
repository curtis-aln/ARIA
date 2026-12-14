#include "microscope_hud.h"

#include "hud_settings.h"
#include "microscope_scale.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <imgui.h>
#include <string>

namespace
{
	// Written as escapes so the result does not depend on the compiler's source encoding.
	constexpr const char* k_micro_utf8 = "\xC2\xB5";

	constexpr float k_tick_px = 7.f;   // height of the end ticks
	constexpr float k_line_px = 2.f;   // thickness of the bar and ticks
	constexpr float k_gap_px = 5.f;    // space between label, bar and magnification

	ImU32 to_im_color(const sf::Color c, const float alpha_scale = 1.f)
	{
		return IM_COL32(c.r, c.g, c.b, static_cast<int>(static_cast<float>(c.a) * alpha_scale));
	}

	// A 1 px dark offset copy underneath keeps the text readable over bright particles.
	void add_text(ImDrawList* dl, const ImVec2 pos, const ImU32 col, const ImU32 shadow, const std::string& s)
	{
		dl->AddText({ pos.x + 1.f, pos.y + 1.f }, shadow, s.c_str());
		dl->AddText(pos, col, s.c_str());
	}

	void add_line(ImDrawList* dl, const ImVec2 a, const ImVec2 b, const ImU32 col, const ImU32 shadow)
	{
		dl->AddLine({ a.x + 1.f, a.y + 1.f }, { b.x + 1.f, b.y + 1.f }, shadow, k_line_px);
		dl->AddLine(a, b, col, k_line_px);
	}

	// The mode's ink colour replaces the HUD colour (alpha is kept). Dark ink gets a light shadow.
	void hud_colours(const ImagingStyle& style, ImU32& col, ImU32& shadow)
	{
		using S = MicroscopeHudSettings;
		sf::Color c = S::color;
		float lum = 1.f;
		if (style.mode != ImagingMode::Standard)
		{
			const auto b = [](const float v) { return static_cast<std::uint8_t>(std::clamp(v, 0.f, 1.f) * 255.f + 0.5f); };
			c = sf::Color(b(style.hud_colour.r), b(style.hud_colour.g), b(style.hud_colour.b), S::color.a);
			lum = luma3(style.hud_colour);
		}
		const float a = static_cast<float>(S::color.a) / 255.f * 0.6f;
		col = to_im_color(c);
		shadow = lum < 0.4f ? to_im_color(sf::Color(255, 255, 255, 255), a) : to_im_color(sf::Color(0, 0, 0, 255), a);
	}
}

void draw_microscope_hud(const float zoom, const sf::Vector2u window_size, const ImagingStyle& style)
{
	using S = MicroscopeHudSettings;
	if (!S::enabled || (!S::show_scale_bar && !S::show_magnification))
		return;
	if (!std::isfinite(zoom) || zoom <= 0.f || !(S::units_per_um > 0.f) || window_size.x == 0 || window_size.y == 0)
		return;

	const double px_per_um = static_cast<double>(zoom) / static_cast<double>(S::units_per_um);

	// Without a bar there is nothing to flicker about; with one, a window narrower than 2.5x can leave gaps.
	microscope_scale::BarLength bar{ 0.0, 0.0 };
	if (S::show_scale_bar)
	{
		const float max_px = std::max(S::bar_max_px, S::bar_min_px * 2.5f);
		bar = microscope_scale::nice_bar(px_per_um, S::bar_min_px, max_px);
	}
	const bool has_bar = bar.microns > 0.0;

	const double mag = microscope_scale::magnification(zoom, S::units_per_um, S::pixel_pitch_um);
	const bool has_mag = S::show_magnification && mag > 0.0;
	if (!has_bar && !has_mag)
		return;

	const std::string label = has_bar
		? microscope_scale::format_length(bar.microns, S::use_micro_sign ? k_micro_utf8 : "u")
		: std::string{};
	const std::string mag_text = has_mag ? microscope_scale::format_magnification(mag) : std::string{};

	const float text_h = ImGui::GetTextLineHeight();
	const float bar_w = has_bar ? static_cast<float>(bar.pixels) : 0.f;
	const float label_w = has_bar ? ImGui::CalcTextSize(label.c_str()).x : 0.f;
	const float mag_w = has_mag ? ImGui::CalcTextSize(mag_text.c_str()).x : 0.f;

	const float block_w = std::max({ bar_w, label_w, mag_w });
	const float bar_section_h = has_bar ? text_h + k_gap_px + k_tick_px + k_line_px : 0.f;
	const float block_h = bar_section_h + (has_bar && has_mag ? k_gap_px : 0.f) + (has_mag ? text_h : 0.f);

	const int corner = std::clamp(S::corner, 0, 3);
	const bool right = (corner & 1) != 0;
	const bool bottom = corner >= 2;

	// Whole pixels, so the 2 px bar stays crisp instead of straddling two pixel rows.
	const float x0 = std::floor(right ? static_cast<float>(window_size.x) - S::margin_px - block_w : S::margin_px);
	const float y0 = std::floor(bottom ? static_cast<float>(window_size.y) - S::margin_px - block_h : S::margin_px);

	ImDrawList* dl = ImGui::GetBackgroundDrawList();
	ImU32 col, shadow;
	hud_colours(style, col, shadow);

	float y = y0;
	if (has_bar)
	{
		// The bar hugs the anchored side; the label is centred over it but kept inside the block.
		const float bx0 = std::floor(right ? x0 + block_w - bar_w : x0);
		const float bx1 = bx0 + bar_w;
		const float label_x = std::floor(std::clamp(bx0 + (bar_w - label_w) * 0.5f, x0, x0 + block_w - label_w));

		add_text(dl, { label_x, y }, col, shadow, label);

		const float line_y = y + text_h + k_gap_px + k_tick_px + k_line_px * 0.5f;
		add_line(dl, { bx0, line_y }, { bx1, line_y }, col, shadow);
		// Ticks sit just inside the ends so the drawn width is exactly the bar length.
		add_line(dl, { bx0 + 1.f, line_y - k_tick_px }, { bx0 + 1.f, line_y }, col, shadow);
		add_line(dl, { bx1 - 1.f, line_y - k_tick_px }, { bx1 - 1.f, line_y }, col, shadow);

		y += bar_section_h + k_gap_px;
	}

	if (has_mag)
		add_text(dl, { std::floor(right ? x0 + block_w - mag_w : x0), y }, col, shadow, mag_text);
}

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

void draw_imaging_label(const ImagingStyle& style, const sf::Vector2u window_size)
{
	using S = MicroscopeHudSettings;
	if (!S::enabled || style.label == nullptr || style.label[0] == '\0' || window_size.x == 0)
		return;

	ImU32 col, shadow;
	hud_colours(style, col, shadow);
	const std::string text = style.label;
	const float w = ImGui::CalcTextSize(text.c_str()).x;
	const ImVec2 pos{ std::floor((static_cast<float>(window_size.x) - w) * 0.5f), std::floor(S::margin_px) };
	add_text(ImGui::GetBackgroundDrawList(), pos, col, shadow, text);
}