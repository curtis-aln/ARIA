#pragma once
#include "../i_tab.h"
#include <vector>

class GraphsTab : public ITab
{
public:
    const char* label() const override { return "Graphs"; }
    void        draw(const SimSnapshot& snap, ImGuiContext& ctx)   override;

private:
    // ── Shared toolbar state ──────────────────────────────────────────────
    static constexpr float k_scroll_window_min = 900.f;      // ~15s @ 60fps
    static constexpr float k_scroll_window_max = 1000000.f;
    float m_scroll_window_ = 40000.f;
    bool  m_recording_ = false;
    float m_record_start_ = 0.f;

    static constexpr float k_window_slider_w = 400.f;
    static constexpr float k_toolbar_gap = 16.f;
    static constexpr const char* k_export_path = "population_export.csv";
    bool m_export_failed_ = false;

    static constexpr float k_left_panel_frac = 0.04f; // fraction of available width
    static constexpr float k_left_panel_min = 260.f;
    static constexpr float k_left_panel_max = 420.f;

    // Population plot constants
    static constexpr float k_extinction_threshold = 10.f; // count below which the sim is "extinct"

    // Event marker mouse hit-test tolerance, as a FRACTION of the visible
    // window width rather than an absolute frame count — an absolute value
    // is meaningless once the window can span anywhere from ~900 to 1.5M
    // frames (0.8 *frames* of tolerance is un-hittable at wide zoom levels).
    static constexpr float k_event_hit_tolerance_frac = 0.003f;

    // Freeze the X window while the user hovers so they can inspect values.
    bool  m_hover_paused_ = false;
    float m_paused_x_max_ = 0.f;

    // ── Population tab toggles ────────────────────────────────────────────
    bool m_show_protozoa_ = true;
    bool m_show_food_ = true;
    bool m_show_total_ = true;
    bool m_show_cell_matter_ = true;
    bool m_show_springs_ = true;
    bool m_show_fill_ = true;
    bool m_show_bands_ = false;
    bool m_show_events_ = false;   // vertical event lines, off by default

    bool m_show_gen_avg_ = true;
    bool m_show_gen_range_ = true;
    bool m_show_gen_dist_ = true;

    // ── Band cache — recomputed only when the history grows or shrinks ────
    struct BandCache
    {
        std::vector<float> plo, phi;   // protozoa band
        std::vector<float> flo, fhi;   // food band
        size_t             valid_for_n = 0;

        // Refresh only when the sample count has changed.
        void refresh(const struct PopulationHistory& h, bool need_protozoa, bool need_food);
    };
    BandCache m_band_cache_;

    // ── Misc tab toggles ──────────────────────────────────────────────────
    bool m_show_mut_rate_ = true;
    bool m_show_mut_range_ = true;
    bool m_show_offspring_ = true;
    bool m_show_lifetime_ = false;
    bool m_show_avg_cells_ = false;
    bool m_show_avg_springs_ = false;
    bool m_show_avg_energy_ = false;

    // When true, force-refit both Y axes on the next misc plot frame.
    bool m_refit_misc_ = false;

    // ── Private draw helpers ──────────────────────────────────────────────
    void draw_stats_sidebar(const SimSnapshot& snapshot, float width, float height);
    void draw_shared_toolbar(const SimSnapshot& snapshot);
    void draw_record_button(float live_frame);
    void draw_export_button(const PopulationHistory& history);
    void draw_population_tab(const SimSnapshot& snapshot);
    void draw_event_markers(const SimSnapshot& snapshot, float x_min, float x_max, float y_top);
    void draw_record_region(float x_max, float y_top);
    void draw_generations_tab(const SimSnapshot& snapshot);
    void draw_misc_tab(const SimSnapshot& snapshot);
};