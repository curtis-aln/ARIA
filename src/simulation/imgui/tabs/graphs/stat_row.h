#pragma once
#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <imgui.h>

// Two-column stat readouts: dim label on the left, value flush against the right edge.
// Right-aligning (rather than using a fixed value column) keeps long labels and a
// scaled UI (FontGlobalScale) from colliding with the value.
namespace StatRow
{
    inline constexpr ImVec4 kWarnColor = { 1.f, 0.3f, 0.3f, 1.f };

    namespace detail
    {
        inline void row(const char* label, const char* value, const ImVec4* color)
        {
            const float right_edge = ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x;

            ImGui::TextDisabled("%s", label);
            ImGui::SameLine();
            ImGui::SetCursorPosX(std::max(ImGui::GetCursorPosX(), right_edge - ImGui::CalcTextSize(value).x));

            if (color) ImGui::TextColored(*color, "%s", value);
            else       ImGui::TextUnformatted(value);
        }

        inline void row_v(const char* label, const ImVec4* color, const char* fmt, va_list args)
        {
            char value[64];
            vsnprintf(value, sizeof value, fmt, args);
            row(label, value, color);
        }
    }

    // Small dim heading with a rule under it, for grouping rows.
    inline void section(const char* title)
    {
        ImGui::TextDisabled("%s", title);
        ImGui::Separator();
    }

    inline void draw(const char* label, const char* fmt, ...)
    {
        va_list args;
        va_start(args, fmt);
        detail::row_v(label, nullptr, fmt, args);
        va_end(args);
    }

    // Same as draw(), with the value in red while `warn` is true.
    inline void draw_warn(const char* label, const bool warn, const char* fmt, ...)
    {
        va_list args;
        va_start(args, fmt);
        detail::row_v(label, warn ? &kWarnColor : nullptr, fmt, args);
        va_end(args);
    }
}