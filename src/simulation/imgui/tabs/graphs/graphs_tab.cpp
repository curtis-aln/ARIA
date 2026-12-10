#include "graphs_tab.h"
#include "population_history.h"
#include <algorithm>
#include <imgui.h>

namespace
{
    constexpr ImVec4 kRecordingButtonColor = { 0.7f, 0.2f, 0.2f, 1.f };
    constexpr ImVec4 kErrorColor = { 1.f, 0.3f, 0.3f, 1.f };
}

// ─────────────────────────────────────────────────────────────────────────────
//  BandCache
// ─────────────────────────────────────────────────────────────────────────────
void GraphsTab::BandCache::refresh(const PopulationHistory& h, const bool need_protozoa, const bool need_food)
{
    if (h.size() == valid_for_n) return;
    valid_for_n = h.size();

    if (need_protozoa) PopulationHistory::compute_band(h.protozoa, plo, phi);
    if (need_food)     PopulationHistory::compute_band(h.food, flo, fhi);
}

// ─────────────────────────────────────────────────────────────────────────────
//  Top-level: stats sidebar on the left, toolbar + tabs on the right
// ─────────────────────────────────────────────────────────────────────────────
void GraphsTab::draw(const SimSnapshot& snap, ImGuiContext&)
{
    const float sidebar_width = std::clamp(ImGui::GetContentRegionAvail().x * k_left_panel_frac,
        k_left_panel_min, k_left_panel_max);
    const float height = -ImGui::GetFrameHeight();   // leave one frame-height free at the bottom

    draw_stats_sidebar(snap, sidebar_width, height);
    ImGui::SameLine();

    ImGui::BeginChild("##graphs_main", { -1.f, height }, false);
    draw_shared_toolbar(snap);

    // EndTabBar() must only run when BeginTabBar() returned true, and EndChild() always runs.
    if (ImGui::BeginTabBar("##graph_tabs"))
    {
        if (ImGui::BeginTabItem("Population")) { draw_population_tab(snap);  ImGui::EndTabItem(); }
        if (ImGui::BeginTabItem("Generations")) { draw_generations_tab(snap); ImGui::EndTabItem(); }
        if (ImGui::BeginTabItem("Misc")) { draw_misc_tab(snap);        ImGui::EndTabItem(); }
        ImGui::EndTabBar();
    }
    ImGui::EndChild();
}

// ─────────────────────────────────────────────────────────────────────────────
//  Shared toolbar
// ─────────────────────────────────────────────────────────────────────────────
void GraphsTab::draw_shared_toolbar(const SimSnapshot& snap)
{
    ImGui::SetNextItemWidth(k_window_slider_w);
    ImGui::SliderFloat("Window (iterations)", &m_scroll_window_,
        k_scroll_window_min, k_scroll_window_max, "%.0f", ImGuiSliderFlags_Logarithmic);
    tip("How many simulation frames the graphs show. Drag right to zoom out. Ctrl+click to type a value.");

    ImGui::SameLine(0, k_toolbar_gap);
    draw_record_button(static_cast<float>(snap.history.current_frame()));

    ImGui::SameLine(0, k_toolbar_gap);
    draw_export_button(snap.history);
}

void GraphsTab::draw_record_button(const float live_frame)
{
    // TODO: record start/end markers on the graph. snap.history is a read-only copy, so
    // history.add_manual_event() from here would be lost; it needs a SimCommand to the sim thread.
    if (m_recording_)
    {
        ImGui::PushStyleColor(ImGuiCol_Button, kRecordingButtonColor);
        if (ImGui::Button("Stop recording"))
            m_recording_ = false;
        ImGui::PopStyleColor();
        tip("Stop shading the recorded region on the Population graph.");
    }
    else
    {
        if (ImGui::Button("Record from here"))
        {
            m_recording_ = true;
            m_record_start_ = live_frame;
        }
        tip("Shade the Population graph from the current frame onward, to mark a stretch of interest.");
    }
}

void GraphsTab::draw_export_button(const PopulationHistory& history)
{
    if (ImGui::Button("Export CSV"))
        m_export_failed_ = !history.export_csv(k_export_path);
    tip("Write every recorded sample to population_export.csv in the working directory.");

    if (m_export_failed_)
    {
        ImGui::SameLine();
        ImGui::TextColored(kErrorColor, "Couldn't write %s", k_export_path);
    }
}