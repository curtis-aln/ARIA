#pragma once

// Drawing vocabulary shared by every Organism sub-tab: palette, small widgets (pill, tile, stat bar, compass)
// and the layout helpers (section / row / tile row / plot panel) the detail views are built from.

#include "../../misc/plot_common.h"
#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <imgui.h>
#include <initializer_list>
#include <vector>
#include <cstdint>

// ─────────────────────────────────────────────────────────────────────────────
//  Energy tab: palette
// ─────────────────────────────────────────────────────────────────────────────
inline static constexpr ImVec4 k_en_col_energy_line = { 0.35f, 0.85f, 0.40f, 1.f };
inline static constexpr ImVec4 k_en_col_nutrients = { 0.20f, 0.60f, 1.00f, 1.f };
inline static constexpr ImVec4 k_en_col_integrity = { 0.85f, 0.80f, 0.25f, 1.f };
inline static constexpr ImVec4 k_en_col_cell_band = { 0.70f, 0.72f, 0.85f, 1.f };

inline static constexpr ImVec4 k_en_col_card_bg = { 0.13f, 0.14f, 0.17f, 1.f };
inline static constexpr ImVec4 k_en_col_card_border = { 0.28f, 0.30f, 0.37f, 1.f };
inline static constexpr ImVec4 k_en_col_cell_bg = { 0.18f, 0.19f, 0.23f, 1.f };
inline static constexpr ImVec4 k_en_col_dim = { 0.55f, 0.58f, 0.65f, 1.f };

inline static constexpr ImVec4 k_en_col_good = { 0.30f, 0.85f, 0.35f, 1.f };
inline static constexpr ImVec4 k_en_col_bad = { 0.90f, 0.30f, 0.30f, 1.f };
inline static constexpr ImVec4 k_en_col_warn = { 1.00f, 0.75f, 0.20f, 1.f };

// Cell state colours (left accent stripe + badge)
inline static constexpr ImVec4 k_en_state_ok = { 0.45f, 0.47f, 0.52f, 1.f };
inline static constexpr ImVec4 k_en_state_starving = { 0.90f, 0.25f, 0.25f, 1.f };
inline static constexpr ImVec4 k_en_state_damaged = { 0.95f, 0.55f, 0.20f, 1.f };
inline static constexpr ImVec4 k_en_state_ready = { 0.30f, 0.85f, 0.35f, 1.f };
inline static constexpr ImVec4 k_en_state_digesting = { 0.65f, 0.50f, 0.95f, 1.f };
inline static constexpr ImVec4 k_en_state_immortal = { 0.35f, 0.85f, 0.85f, 1.f };

inline static constexpr ImVec4 k_col_schedule = { 0.45f, 0.75f, 1.00f, 1.f };   // age / ceiling / "where the schedule is heading"

// Old names for two colours that disagreed with the Energy palette above. TODO: delete once nothing uses them.
inline static constexpr ImVec4 nutrients_bar_col = k_en_col_nutrients;
inline static constexpr ImVec4 integrity_bar_col = k_en_col_integrity;

inline constexpr float k_speed_ref = 0.5f;   // speed at which the compass arrow reaches ~76% of its radius; tune to your sim

inline ImU32 col32(const ImVec4& c) { return ImGui::ColorConvertFloat4ToU32(c); }   // alpha taken from the colour
inline ImU32 col32(const ImVec4& c, const float a) { return ImGui::ColorConvertFloat4ToU32({ c.x, c.y, c.z, a }); }

inline bool hover_rect(const ImVec2 a, const ImVec2 b) { return ImGui::IsWindowHovered() && ImGui::IsMouseHoveringRect(a, b); }

// Rounded status chip, right-aligned to `right_mid`.
inline void draw_pill(ImDrawList* dl, const ImVec2 right_mid, const char* text, const ImVec4& col)
{
	const ImVec2 ts = ImGui::CalcTextSize(text);
	constexpr float padx = 7.f;
	const float h = ts.y + 4.f;
	const ImVec2 p0 = { right_mid.x - ts.x - padx * 2.f, right_mid.y - h * 0.5f };
	const ImVec2 p1 = { right_mid.x, right_mid.y + h * 0.5f };
	dl->AddRectFilled(p0, p1, col32(col, 0.22f), h * 0.5f);
	dl->AddRect(p0, p1, col32(col, 0.80f), h * 0.5f, 0, 1.f);
	dl->AddText({ p0.x + padx, p0.y + 2.f }, col32(col, 1.f), text);
}

// Dark tile: big number, dim label underneath, inset accent bar on the left.
inline void draw_tile(ImDrawList* dl, const ImVec2 p0, const ImVec2 size, const char* value, const char* label, const ImVec4& accent)
{
	const ImVec2 p1 = { p0.x + size.x, p0.y + size.y };
	dl->AddRectFilled(p0, p1, IM_COL32(26, 28, 34, 255), 5.f);
	dl->AddRectFilled({ p0.x + 4.f, p0.y + 7.f }, { p0.x + 7.f, p1.y - 7.f }, col32(accent, 1.f), 1.5f);
	ImFont* font = ImGui::GetFont();
	const float fs = ImGui::GetFontSize();
	dl->AddText(font, fs * 1.35f, { p0.x + 13.f, p0.y + 3.f }, IM_COL32(232, 236, 246, 255), value);
	dl->AddText({ p0.x + 13.f, p0.y + 3.f + fs * 1.35f }, IM_COL32(135, 141, 158, 255), label);
}

// Velocity compass: arrow points where the organism is heading (screen space, +y down), length = speed.
inline void draw_compass(ImDrawList* dl, const ImVec2 c, const float r, const float vx, const float vy, const float speed)
{
	dl->AddCircleFilled(c, r, IM_COL32(26, 28, 34, 255), 40);
	dl->AddCircle(c, r * 0.5f, IM_COL32(255, 255, 255, 16), 32, 1.f);
	dl->AddLine({ c.x - r, c.y }, { c.x + r, c.y }, IM_COL32(255, 255, 255, 16));
	dl->AddLine({ c.x, c.y - r }, { c.x, c.y + r }, IM_COL32(255, 255, 255, 16));
	dl->AddCircle(c, r, IM_COL32(255, 255, 255, 45), 40, 1.f);

	const float mag = std::sqrt(vx * vx + vy * vy);
	const float t = std::tanh(speed / k_speed_ref);
	const float len = (r - 5.f) * t;
	if (mag > 1e-6f && len > 2.f)
	{
		const ImVec2 d = { vx / mag, vy / mag };
		const ImVec2 n = { -d.y, d.x };
		const ImU32 col = IM_COL32(static_cast<int>(100 + 30 * t), static_cast<int>(150 + 85 * t), static_cast<int>(210 + 45 * t), 255);
		const float head = std::min(7.f, len * 0.7f);
		const ImVec2 tip = { c.x + d.x * len, c.y + d.y * len };
		const ImVec2 base = { tip.x - d.x * head, tip.y - d.y * head };
		dl->AddLine(c, base, col, 2.5f);
		dl->AddTriangleFilled(tip, { base.x + n.x * head * 0.55f, base.y + n.y * head * 0.55f },
			{ base.x - n.x * head * 0.55f, base.y - n.y * head * 0.55f }, col);
	}
	dl->AddCircleFilled(c, 2.5f, IM_COL32(220, 228, 245, 255), 12);
}

// Rounded stat bar: name left, value right, gloss strip, red pulsing outline below `pulse_below`.
inline void stat_bar(const char* name, const float value, const float max_value, const ImVec4& col, const float pulse_below = 0.f,
	const char* value_fmt = "%.0f / %.0f")
{
	constexpr float h = 18.f;
	const float w = ImGui::GetContentRegionAvail().x;
	const ImVec2 p0 = ImGui::GetCursorScreenPos(), p1 = { p0.x + w, p0.y + h };
	ImGui::Dummy({ w, h });

	const float f = max_value > 0.f ? std::clamp(value / max_value, 0.f, 1.f) : 0.f;
	ImDrawList* dl = ImGui::GetWindowDrawList();

	dl->AddRectFilled(p0, p1, IM_COL32(26, 28, 34, 255), 5.f);
	if (f > 0.f)
	{
		const float fx = p0.x + w * f;
		dl->AddRectFilled(p0, { fx, p1.y }, col32(col, 0.90f), 5.f);
		dl->AddRectFilled({ p0.x + 2.f, p0.y + 2.f }, { std::max(p0.x + 2.f, fx - 2.f), p0.y + h * 0.42f },
			IM_COL32(255, 255, 255, 30), 3.f);   // gloss
	}

	if (f < pulse_below)
	{
		const float pulse = 0.5f + 0.5f * std::sin(static_cast<float>(ImGui::GetTime()) * 6.f);
		dl->AddRect(p0, p1, IM_COL32(255, 70, 70, static_cast<int>(70 + 150 * pulse)), 5.f, 0, 1.5f);
	}
	else
		dl->AddRect(p0, p1, IM_COL32(255, 255, 255, 22), 5.f);

	char val[32];
	snprintf(val, sizeof val, value_fmt, value, max_value);
	const float ty = p0.y + (h - ImGui::GetTextLineHeight()) * 0.5f;
	const auto shadowed = [&](const ImVec2 p, const char* s)
		{
			dl->AddText({ p.x + 1.f, p.y + 1.f }, IM_COL32(0, 0, 0, 170), s);
			dl->AddText(p, IM_COL32(240, 243, 250, 255), s);
		};
	shadowed({ p0.x + 7.f, ty }, name);
	shadowed({ p1.x - 6.f - ImGui::CalcTextSize(val).x, ty }, val);

	if (hover_rect(p0, p1))
		ImGui::SetTooltip("%s  %.1f%%", name, f * 100.f);
}

// ─────────────────────────────────────────────────────────────────────────────
//  Layout helpers
// ─────────────────────────────────────────────────────────────────────────────
namespace org_ui
{
	inline constexpr float k_plot_panel_w = 500.f;   // footprint shared by the wave, growth and death plot panels
	inline constexpr float k_label_column = 104.f;

	struct Status { const char* text; ImVec4 color; };

	// Dim title on the left, status pill on the right.
	inline void draw_status_header(const char* title, const Status& status)
	{
		const ImVec2 line = ImGui::GetCursorScreenPos();
		const ImVec2 pill_right_mid = { line.x + ImGui::GetContentRegionAvail().x, line.y + ImGui::GetTextLineHeight() * 0.5f };
		draw_pill(ImGui::GetWindowDrawList(), pill_right_mid, status.text, status.color);
		ImGui::TextDisabled("%s", title);
		ImGui::Spacing();
	}

	inline void section(const char* title)
	{
		ImGui::Spacing();
		ImGui::TextDisabled("%s", title);
		ImGui::Separator();
	}

	// "label        value" with the value starting at `label_column`; `color` may be null.
	inline void row_v(const float label_column, const char* label, const ImVec4* color, const char* fmt, va_list args)
	{
		ImGui::TextDisabled("%s", label);
		ImGui::SameLine(label_column);
		if (color) ImGui::TextColoredV(*color, fmt, args);
		else       ImGui::TextV(fmt, args);
	}

	// "label        value": dim label, value in a second column.
	IM_FMTARGS(2) inline void row(const char* label, const char* fmt, ...)
	{
		va_list args;
		va_start(args, fmt);
		row_v(k_label_column, label, nullptr, fmt, args);
		va_end(args);
	}

	IM_FMTARGS(3) inline void row(const char* label, const ImVec4& color, const char* fmt, ...)
	{
		va_list args;
		va_start(args, fmt);
		row_v(k_label_column, label, &color, fmt, args);
		va_end(args);
	}

	// Position of `key` in an ascending key list, or -1 if absent.
	[[nodiscard]] inline int index_of_sorted_key(const std::vector<uint32_t>& sorted_keys, const uint32_t key)
	{
		const auto it = std::lower_bound(sorted_keys.begin(), sorted_keys.end(), key);
		return (it != sorted_keys.end() && *it == key) ? static_cast<int>(it - sorted_keys.begin()) : -1;
	}

	// "3" for a known index, "?" for -1 (e.g. a cell that is not in this organism).
	struct IndexLabel
	{
		char text[12];
		explicit IndexLabel(const int index)
		{
			if (index >= 0) std::snprintf(text, sizeof text, "%d", index);
			else            std::snprintf(text, sizeof text, "?");
		}
	};

	// A row of equal-width draw_tile()s filling the available width.
	struct TileSpec
	{
		char        value[24];
		const char* label;
		ImVec4      accent;
	};

	IM_FMTARGS(3) inline TileSpec make_tile(const char* label, const ImVec4& accent, const char* fmt, ...)
	{
		TileSpec tile{ {}, label, accent };
		va_list args;
		va_start(args, fmt);
		std::vsnprintf(tile.value, sizeof tile.value, fmt, args);
		va_end(args);
		return tile;
	}

	inline void draw_tile_row(const std::initializer_list<TileSpec> tiles)
	{
		constexpr float height = 38.f;
		const float gap = ImGui::GetStyle().ItemSpacing.x;
		const float width = (ImGui::GetContentRegionAvail().x - gap * static_cast<float>(tiles.size() - 1)) / static_cast<float>(tiles.size());

		ImVec2 origin = ImGui::GetCursorScreenPos();
		ImDrawList* draw_list = ImGui::GetWindowDrawList();
		for (const TileSpec& tile : tiles)
		{
			draw_tile(draw_list, origin, { width, height }, tile.value, tile.label, tile.accent);
			origin.x += width + gap;
		}
		ImGui::Dummy({ 0.f, height });
	}

	[[nodiscard]] inline float safe_frac(const float numerator, const float denominator)
	{
		return denominator > 0.f ? std::clamp(numerator / denominator, 0.f, 1.f) : 0.f;
	}

	// ── Panel opacity ────────────────────────────────────────────────────────
	inline constexpr float k_theme_child_alpha = 0.60f;   // keep in sync with ImGuiCol_ChildBg in theme.h

	// 1 at the theme's child-background alpha, lower when the control panel's opacity slider is turned down.
	// Fills drawn by hand multiply their alpha by this so they fade together with the panel.
	[[nodiscard]] inline float panel_opacity()
	{
		return std::clamp(ImGui::GetStyleColorVec4(ImGuiCol_ChildBg).w / k_theme_child_alpha, 0.f, 1.f);
	}

	// Rounded child panel a touch lighter than whatever is behind it. It takes the panel's own alpha, so it fades with
	// the opacity slider. The style only matters while BeginChild runs, so it is popped straight away.
	// The caller must always call EndChild().
	inline bool begin_card(const char* id, const float width)
	{
		constexpr float lift = 0.04f;
		ImVec4 background = ImGui::GetStyleColorVec4(ImGuiCol_ChildBg);
		background.x += lift;
		background.y += lift;
		background.z += lift;

		ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 5.f);
		ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, { 8.f, 6.f });
		ImGui::PushStyleColor(ImGuiCol_ChildBg, background);
		ImGui::PushStyleColor(ImGuiCol_Border, k_en_col_card_border);
		const bool open = ImGui::BeginChild(id, { width, -1.f }, true, ImGuiWindowFlags_NoScrollbar);
		ImGui::PopStyleColor(2);
		ImGui::PopStyleVar(2);
		return open;
	}

	// "label            value" with the value right-aligned to the edge of the available width. `color` may be null.
	inline void row_right_v(const char* label, const ImVec4* color, const char* fmt, va_list args)
	{
		char text[64];
		std::vsnprintf(text, sizeof text, fmt, args);

		ImGui::TextUnformatted(label);
		ImGui::SameLine();
		const float padding = ImGui::GetContentRegionAvail().x - ImGui::CalcTextSize(text).x;
		if (padding > 0.f)
			ImGui::SetCursorPosX(ImGui::GetCursorPosX() + padding);
		if (color) ImGui::TextColored(*color, "%s", text);
		else       ImGui::TextUnformatted(text);
	}

	IM_FMTARGS(2) inline void row_right(const char* label, const char* fmt, ...)
	{
		va_list args;
		va_start(args, fmt);
		row_right_v(label, nullptr, fmt, args);
		va_end(args);
	}

	IM_FMTARGS(3) inline void row_right(const char* label, const ImVec4& color, const char* fmt, ...)
	{
		va_list args;
		va_start(args, fmt);
		row_right_v(label, &color, fmt, args);
		va_end(args);
	}

	// Joined rounded buttons; returns true when the selection changed.
	inline bool segmented_control(const char* id, const char* const* labels, const int count, int& selected)
	{
		constexpr float h_pad = 8.f;
		constexpr float rounding = 4.f;

		ImDrawList* dl = ImGui::GetWindowDrawList();
		const float height = ImGui::GetFrameHeight();
		bool changed = false;

		ImGui::PushID(id);
		for (int i = 0; i < count; ++i)
		{
			const ImVec2 text_size = ImGui::CalcTextSize(labels[i]);
			const ImVec2 p0 = ImGui::GetCursorScreenPos();
			const ImVec2 p1{ p0.x + text_size.x + h_pad * 2.f, p0.y + height };

			ImGui::PushID(i);
			if (ImGui::InvisibleButton("##segment", { p1.x - p0.x, height }) && selected != i)
			{
				selected = i;
				changed = true;
			}
			const bool hovered = ImGui::IsItemHovered();
			ImGui::PopID();

			// Only the outer ends are rounded so the segments read as one control
			ImDrawFlags corners = ImDrawFlags_RoundCornersNone;
			if (count == 1)            corners = ImDrawFlags_RoundCornersAll;
			else if (i == 0)           corners = ImDrawFlags_RoundCornersLeft;
			else if (i == count - 1)   corners = ImDrawFlags_RoundCornersRight;

			const bool active = selected == i;
			const ImU32 fill = active ? IM_COL32(62, 92, 158, 255)
				: hovered ? IM_COL32(48, 51, 64, 255)
				: IM_COL32(36, 38, 48, 255);
			dl->AddRectFilled(p0, p1, fill, rounding, corners);
			dl->AddRect(p0, p1, IM_COL32(72, 76, 94, 255), rounding, corners);
			dl->AddText({ p0.x + h_pad, p0.y + (height - text_size.y) * 0.5f },
				active ? IM_COL32(240, 244, 255, 255) : IM_COL32(180, 186, 205, 255), labels[i]);

			if (i + 1 < count)
				ImGui::SameLine(0.f, 0.f);
		}
		ImGui::PopID();
		return changed;
	}

	// ── Plot panels ──────────────────────────────────────────────────────────
	// A bordered child with transparent ImPlot styling for the lifetime of the object.
	struct PlotPanel
	{
		explicit PlotPanel(const char* id) { ImGui::BeginChild(id, { k_plot_panel_w, -1.f }, true); }
		~PlotPanel() { ImGui::EndChild(); }
		PlotPanel(const PlotPanel&) = delete;
		PlotPanel& operator=(const PlotPanel&) = delete;

	private:
		TransparentPlotStyleScope plot_style_;
	};

	struct LegendItem { const char* text; ImVec4 colour; };

	// One line of coloured series names, then an optional dim note.
	inline void draw_legend(const std::initializer_list<LegendItem> items, const char* note = nullptr)
	{
		bool first = true;
		for (const LegendItem& item : items)
		{
			if (!first)
				ImGui::SameLine();
			first = false;
			ImGui::TextColored(item.colour, "%s", item.text);
		}
		if (note)
		{
			ImGui::SameLine();
			ImGui::TextDisabled("%s", note);
		}
	}

	// Height of the upper of two stacked plots: `share` of what is left after one legend line.
	[[nodiscard]] inline float upper_plot_height(const float share)
	{
		const float legend_line = ImGui::GetTextLineHeight() + ImGui::GetStyle().ItemSpacing.y;
		return std::max(60.f, (ImGui::GetContentRegionAvail().y - legend_line) * share);
	}
}