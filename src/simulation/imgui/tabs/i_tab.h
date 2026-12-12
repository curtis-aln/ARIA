#pragma once
#include "../../context/sim_snapshot.h"
#include "../../context/sim_command.h"
#include <algorithm>
#include <cfloat>
#include <cmath>
#include <optional>
#include <type_traits>
#include <imgui.h>
#include <simulation/imgui/misc/popup_warning.h>

// Horizontal progress bar with a colour override and an overlay string.
inline void colored_bar(const float fraction, const ImVec4& color,
    const char* overlay, const ImVec2 size = { -1.f, 10.f })
{
    ImGui::PushStyleColor(ImGuiCol_PlotHistogram, color);
    ImGui::ProgressBar(fraction, size, overlay);
    ImGui::PopStyleColor();
}


inline void labeled_bar(const char* prefix, const float fraction,
    const ImVec4& color, const char* overlay, float bar_height)
{
    ImGui::TextDisabled("%s", prefix);
    ImGui::SameLine();
    colored_bar(fraction, color, overlay, { -1.f, bar_height });
}

// One cycle of sin(f*t + phase) is 2*pi/f frames
inline int safe_time_period(const float frequency, int max_period)
{
    constexpr float two_pi = 6.28318530718f;
    if (std::abs(frequency) < 1e-6f) return 120;
    return std::clamp(static_cast<int>(std::lround(two_pi / std::abs(frequency))), 1, max_period);
}

// Analytical min/max of A*sin(...)+D clamped to [lo, hi].
// sin ranges over [-1, 1] so the wave spans [D-|A|, D+|A|].
inline void wave_range(const float A, const float D, const float lo, const float hi,
    float& out_min, float& out_max)
{
    out_min = std::clamp(D - std::abs(A), lo, hi);
    out_max = std::clamp(D + std::abs(A), lo, hi);
}

// Green-to-red gradient: green at f=1, red at f=0.
inline ImVec4 fraction_color(const float f)
{
    return f > 0.5f ? ImVec4{ 2.f * (1.f - f), 1.f, 0.2f, 1.f }
    : ImVec4{ 1.f, 2.f * f,     0.2f, 1.f };
}

// Same as colored_bar; kept so existing callers still compile.
inline void colored_progress(const float fraction, const ImVec4 color,
    const char* label, const ImVec2 size = { -1.f, 10.f })
{
    colored_bar(fraction, color, label, size);
}

// ── Shared panel layout ───────────────────────────────────────────────────────

constexpr float kTabLabelFraction = 0.40f;   // share of a panel's width given to row labels
constexpr int   kTabHoldFrames = 8;       // frames to keep showing a just-edited value (see ITab::held_or)

// Window-relative x where sliders start in the current panel. Set by TabPanel, read by ITab::row_label.
inline float g_tab_slider_x = 0.f;

// Width of one of `columns` equal panels laid out side by side with SameLine().
inline float tab_column_width(const int columns)
{
    const float total = ImGui::GetContentRegionAvail().x;
    const float sp = ImGui::GetStyle().ItemSpacing.x;
    return (total - sp * static_cast<float>(columns - 1)) / static_cast<float>(columns);
}

// A titled, bordered child panel. Ends itself when it goes out of scope.
// Optional right-aligned readout on the title line. Titles must be unique within a tab (used as the ImGui id).
struct TabPanel
{
    TabPanel(const char* title, const float w, const float h,
        const char* right_text = nullptr, const ImVec4& right_color = { 1.f, 1.f, 1.f, 1.f },
        const bool header_separator = true)
    {
        ImGui::BeginChild(title, { w, h }, true);

        const float x0 = ImGui::GetCursorPosX();
        const float avail = ImGui::GetContentRegionAvail().x;
        g_tab_slider_x = x0 + avail * kTabLabelFraction;

        ImGui::TextDisabled("%s", title);
        if (right_text)
        {
            const float tw = ImGui::CalcTextSize(right_text).x;
            ImGui::SameLine();
            ImGui::SetCursorPosX(x0 + avail - tw);
            ImGui::TextColored(right_color, "%s", right_text);
        }
        if (header_separator)
            ImGui::Separator();
    }

    ~TabPanel() { ImGui::EndChild(); }

    TabPanel(const TabPanel&) = delete;
    TabPanel& operator=(const TabPanel&) = delete;
};

// Indents for the lifetime of the object.
struct ScopedIndent
{
    ScopedIndent() { ImGui::Indent(); }
    ~ScopedIndent() { ImGui::Unindent(); }

    ScopedIndent(const ScopedIndent&) = delete;
    ScopedIndent& operator=(const ScopedIndent&) = delete;
};

struct ITab
{
    virtual ~ITab() = default;
    virtual const char* label() const = 0;
    // snap is READ-ONLY display data
    // toggles is a mutable COPY you can write into freely
    virtual void draw(const SimSnapshot& snap, ImGuiContext& ctx) = 0;

    // ── Toggle checkboxes, one overload per toggle struct ──────────────────
    // Overload resolution picks the right one from the type of `field`
    // (e.g. &WorldToggles::paused vs &FoodToggles::food_mitosis), so call
    // sites don't need to know or care which one they're hitting.
    // Each returns the checkbox's current value, so sub-options can be shown with
    //     const bool on = toggle(...);  tip("...");  if (on) { ... }
    // tip() after toggle() covers the checkbox and its [shortcut] label.

    bool toggle(const SimSnapshot& snap, ImGuiContext& ctx, const char* label, bool WorldToggles::* field, const char* shortcut = nullptr)
    {
        const auto updated = checkbox_toggle(snap.world_toggles, label, field, shortcut);
        if (updated)
            ctx.push({ .section = CommandSection::WorldEvent, .type = CommandType::SetWorldToggles, .world_toggles = *updated });
        return toggled_value(updated, snap.world_toggles, field);
    }

    bool toggle(const SimSnapshot& snap, ImGuiContext& ctx, const char* label, bool CellManagerToggles::* field, const char* shortcut = nullptr)
    {
        const auto updated = checkbox_toggle(snap.cell_toggles, label, field, shortcut);
        if (updated)
            ctx.push({ .section = CommandSection::CellManagerEvent, .type = CommandType::SetCellToggles, .cell_toggles = *updated });
        return toggled_value(updated, snap.cell_toggles, field);
    }

    bool toggle(const SimSnapshot& snap, ImGuiContext& ctx, const char* label, bool FoodToggles::* field, const char* shortcut = nullptr)
    {
        const auto updated = checkbox_toggle(snap.food_toggles, label, field, shortcut);
        if (updated)
            ctx.push({ .section = CommandSection::FoodManagerEvent, .type = CommandType::SetFoodToggles, .food_toggles = *updated });
        return toggled_value(updated, snap.food_toggles, field);
    }

    bool toggle(const SimSnapshot& snap, ImGuiContext& ctx, const char* label, bool SimulationToggles::* field, const char* shortcut = nullptr)
    {
        const auto updated = checkbox_toggle(snap.sim_toggles, label, field, shortcut);
        if (updated)
            ctx.push({ .section = CommandSection::SimulationEvent, .type = CommandType::SetSimToggles, .sim_toggles = *updated });
        return toggled_value(updated, snap.sim_toggles, field);
    }

    // Food checkbox that edits ctx.food_toggles (the UI-side copy) so it responds instantly, then
    // pushes the whole struct. Use this instead of toggle() where the snapshot lags behind the click.
    static bool toggle_local(ImGuiContext& ctx, const char* label, bool FoodToggles::* field,
        const char* tip_text = nullptr)
    {
        const auto updated = checkbox_toggle(ctx.food_toggles, label, field, nullptr);
        tip(tip_text);
        if (updated)
        {
            ctx.food_toggles = *updated;
            ctx.push({ .section = CommandSection::FoodManagerEvent, .type = CommandType::SetFoodToggles, .food_toggles = ctx.food_toggles });
        }
        return ctx.food_toggles.*field;
    }

    // Sends ctx.world_toggles to the sim. Edit the field(s) on ctx.world_toggles first.
    static void push_world_toggles(ImGuiContext& ctx)
    {
        ctx.push({ .section = CommandSection::WorldEvent, .type = CommandType::SetWorldToggles, .world_toggles = ctx.world_toggles });
    }

    // Wrapped tooltip for the last item drawn. Hidden while the item is being dragged.
    static void tip(const char* text)
    {
        if (!text || !ImGui::IsItemHovered() || ImGui::IsItemActive())
            return;
        ImGui::BeginTooltip();
        ImGui::PushTextWrapPos(ImGui::GetFontSize() * 24.f);
        ImGui::TextUnformatted(text);
        ImGui::PopTextWrapPos();
        ImGui::EndTooltip();
    }

    // ── Command sliders ─────────────────────────────────────────────────────
    // Never write the setting directly: they show `live` and push a command when the user edits.
    // The sim thread applies commands a little after they're pushed, so for a few frames after an
    // edit the slider keeps showing the value the user chose instead of flickering back (held_or).
    //
    // `label` non-empty -> a row label on the left and the slider fills the rest of the row (aligned
    //                      at the panel's label column, see TabPanel).
    // `label` empty     -> a full-width slider; put the text in `fmt` ("Min Speed %.4f").
    // lo / hi / fmt are in DISPLAY units. `scale` converts live -> display (e.g. 100 for percent);
    // the command carries the unscaled value. Each slider uses its CommandType as its id, so use
    // one slider per CommandType in a panel.

    static bool cmd_slider_float(ImGuiContext& ctx, const CommandSection section, const char* label,
        const float live, const float lo, const float hi, const char* fmt, const CommandType type,
        const char* tip_text = nullptr, const ImGuiSliderFlags flags = 0, const float scale = 1.f)
    {
        ImGui::PushID(static_cast<int>(type));
        if (label && *label)
            row_label(label, tip_text);

        const bool changed = float_slider_core(ctx, { .section = section, .type = type }, live, lo, hi, fmt, flags, scale, -FLT_MIN);
        tip(tip_text);
        ImGui::PopID();
        return changed;
    }

    // Slider for a command the caller has already filled in (section, type, targets...); only float_val comes from the slider.
    static bool cmd_slider_float_for(ImGuiContext& ctx, const SimCommand& command, const float live, const float lo, const float hi,
        const char* fmt, const float width = -FLT_MIN)
    {
        ImGui::PushID(static_cast<int>(command.type));
        const bool changed = float_slider_core(ctx, command, live, lo, hi, fmt, 0, 1.f, width);
        ImGui::PopID();
        return changed;
    }

    // Unlabelled slider for one parameter of one particular cell or tendon: the command carries
    // `target_idx` (SimCommand::cell_tendon_idx). `width` lets several sit side by side on a row.
    static bool cmd_slider_float_at(ImGuiContext& ctx, const CommandSection section, const int target_idx,
        const float live, const float lo, const float hi, const char* fmt, const CommandType type,
        const float width = -FLT_MIN)
    {
        SimCommand cmd{ .section = section, .type = type };
        cmd.cell_tendon_idx = target_idx;
        return cmd_slider_float_for(ctx, cmd, live, lo, hi, fmt, width);
    }

    static bool cmd_slider_int(ImGuiContext& ctx, const CommandSection section, const char* label,
        const int live, const int lo, int hi, const char* fmt, const CommandType type,
        const char* tip_text = nullptr, const ImGuiSliderFlags flags = 0)
    {
        hi = std::max(hi, lo);

        ImGui::PushID(static_cast<int>(type));
        if (label && *label)
            row_label(label, tip_text);
        ImGui::SetNextItemWidth(-FLT_MIN);

        int v = held_or(live);
        const bool changed = ImGui::SliderInt("##v", &v, lo, hi, fmt, flags | ImGuiSliderFlags_AlwaysClamp);

        if (changed)
        {
            hold(v);
            SimCommand cmd;
            cmd.section = section;
            cmd.type = type;
            cmd.int_val = v;
            ctx.push(cmd);
        }
        else if (ImGui::IsItemActive())
            hold(v);

        tip(tip_text);
        ImGui::PopID();
        return changed;
    }

    // Label on the left, then positions the cursor so the next widget fills the rest of the row.
    static void row_label(const char* text, const char* tip_text)
    {
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(text);
        tip(tip_text);
        ImGui::SameLine(g_tab_slider_x);
        ImGui::SetNextItemWidth(-FLT_MIN);
    }

    // Value to display for the item being drawn: `live`, unless the user edited it in the last few
    // frames. Must be called inside the item's PushID scope.
    template <typename T>
    static T held_or(const T live)
    {
        ImGuiStorage* store = ImGui::GetStateStorage();
        if (ImGui::GetFrameCount() > store->GetInt(ImGui::GetID("hold_until"), 0))
            return live;

        if constexpr (std::is_floating_point_v<T>)
            return store->GetFloat(ImGui::GetID("hold_value"), live);
        else
            return static_cast<T>(store->GetInt(ImGui::GetID("hold_value"), static_cast<int>(live)));
    }

    template <typename T>
    static void hold(const T value)
    {
        ImGuiStorage* store = ImGui::GetStateStorage();
        store->SetInt(ImGui::GetID("hold_until"), ImGui::GetFrameCount() + kTabHoldFrames);

        if constexpr (std::is_floating_point_v<T>)
            store->SetFloat(ImGui::GetID("hold_value"), value);
        else
            store->SetInt(ImGui::GetID("hold_value"), static_cast<int>(value));
    }

    // Slider that mirrors a value from the sim and pushes `type` only when the user moves it.
    // Older API; cmd_slider_float does the same plus holding the edited value.
    bool synced_slider(ImGuiContext& ctx, const char* id, float& value, const float synced,
        const float lo, const float hi, const char* fmt,
        const CommandSection section, const CommandType type, const char* tooltip,
        const ImGuiSliderFlags flags = 0)
    {
        value = synced;
        ImGui::SetNextItemWidth(-1.f);
        const bool changed = ImGui::SliderFloat(id, &value, lo, hi, fmt, flags);
        if (changed)
        {
            SimCommand cmd{ .section = section, .type = type, .float_val = value };
            ctx.push(cmd);
        }
        tip(tooltip);
        return changed;
    }

    // Draws a single button that is visually "pressed" when current_value == option_value,
    // and on click pushes a SimCommand carrying option_value in the given SimCommand field.
    // ValueT must match the type of `field` (int, float, bool, or a scoped enum stored as int).
    template <typename ValueT>
    bool mode_button(ImGuiContext& ctx, CommandSection section, CommandType type,
        ValueT SimCommand::* field, const char* label,
        ValueT current_value, ValueT option_value,
        const ImVec4& active_color, const ImVec2& size = { 0.f, 0.f })
    {
        const bool is_active = (current_value == option_value);

        if (is_active)
        {
            ImGui::PushStyleColor(ImGuiCol_Button, active_color);
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, active_color);
            ImGui::PushStyleColor(ImGuiCol_ButtonActive, active_color);
        }

        const bool clicked = ImGui::Button(label, size);

        if (is_active)
            ImGui::PopStyleColor(3);

        if (clicked)
        {
            SimCommand cmd{ .section = section, .type = type };
            cmd.*field = option_value;
            ctx.push(cmd);
        }

        return clicked;
    }

    // One entry in a mutually-exclusive mode-button row.
    template <typename ValueT>
    struct ModeOption
    {
        const char* label;
        ValueT      value;
    };

    template <typename ValueT, size_t N>
    void mode_button_row(ImGuiContext& ctx, CommandSection section, CommandType type,
        ValueT SimCommand::* field, const ModeOption<ValueT>(&options)[N],
        ValueT current_value, const ImVec4& active_color, float height = 0.f)
    {
        const float spacing = ImGui::GetStyle().ItemSpacing.x;
        const float total_w = ImGui::GetContentRegionAvail().x;
        const float btn_w = (total_w - spacing * static_cast<float>(N - 1)) / static_cast<float>(N);

        for (size_t i = 0; i < N; ++i)
        {
            if (i > 0) ImGui::SameLine();
            mode_button(ctx, section, type, field, options[i].label,
                current_value, options[i].value, active_color, { btn_w, height });
        }
    }

    void slider_float_cmd(ImGuiContext& ctx, const char* label, float current, float min, float max,
        const char* fmt, CommandSection section, CommandType type)
    {
        float val = current;
        if (ImGui::SliderFloat(label, &val, min, max, fmt))
        {
            SimCommand cmd;
            cmd.section = section;
            cmd.type = type;
            cmd.float_val = val;
            ctx.push(cmd);
        }
    }

private:
    // Slider body shared by the float command sliders; call inside the caller's PushID scope.
    static bool float_slider_core(ImGuiContext& ctx, SimCommand cmd, const float live, const float lo, float hi,
        const char* fmt, const ImGuiSliderFlags flags, const float scale, const float width)
    {
        hi = std::max(hi, lo);
        ImGui::SetNextItemWidth(width);

        float v = held_or(live * scale);
        const bool changed = ImGui::SliderFloat("##v", &v, lo, hi, fmt, flags | ImGuiSliderFlags_AlwaysClamp);
        if (changed)
        {
            hold(v);
            cmd.float_val = v / scale;
            ctx.push(cmd);
        }
        else if (ImGui::IsItemActive())
            hold(v);
        return changed;
    }

    // Shared checkbox+shortcut logic for the toggle() overloads.
    // Returns the updated struct only if the checkbox was actually clicked,
    // so callers can tell "no change" apart from "changed to false".
    // The checkbox and its [shortcut] are grouped so tip() covers both.
    template <typename ToggleT>
    static std::optional<ToggleT> checkbox_toggle(const ToggleT& current, const char* label, bool ToggleT::* field, const char* shortcut)
    {
        bool val = current.*field;

        ImGui::BeginGroup();
        const bool changed = ImGui::Checkbox(label, &val);
        if (shortcut)
        {
            ImGui::SameLine();
            ImGui::TextDisabled("[%s]", shortcut);
        }
        ImGui::EndGroup();

        if (!changed)
            return std::nullopt;

        ToggleT updated = current;
        updated.*field = val;
        return updated;
    }

    // The checkbox's value after this frame: the new one if it was clicked, else the current one.
    template <typename ToggleT>
    static bool toggled_value(const std::optional<ToggleT>& updated, const ToggleT& current, bool ToggleT::* field)
    {
        return updated ? (*updated).*field : current.*field;
    }
};