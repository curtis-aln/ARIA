#pragma once
#include "../i_tab.h"
#include "energy/energy_history.h"
#include "cells_springs/death_history.h"
#include "cells_springs/growth_history.h"
#include "organism_ui.h"
#include <cstdint>
#include <entities/body/body.h>
#include <entities/cell/cell.h>
#include <entities/spring/spring.h>
#include <imgui.h>
#include <managers/cell_manager/organism_tracker/organism_tracker.h>
#include <SFML/System/Vector2.hpp>
#include <simulation/context/sim_command.h>
#include <simulation/context/sim_snapshot.h>
#include <limits>
#include <vector>
#include <limits>
#include <cmath>

// ─────────────────────────────────────────────────────────────────────────────
//  Genes tab: view state (everything else is read from the snapshot each frame)
// ─────────────────────────────────────────────────────────────────────────────
enum class GenesMetric : uint8_t { Value, Gene, Sigma };

struct GenesTabState
{
	GenesMetric metric = GenesMetric::Value;
	bool     sort_by_spread = false;
	bool     hide_converged = false;
	bool     show_flags = true;
	char     filter[32] = {};
	uint32_t closed_groups = 0;       // bit per GeneGroup, 1 = folded
	bool     initialised = false;
	bool     sel_is_tendon = false;   // which genome kind the inspector shows
	int      sel_gene = 0;
	int      wave_window = 240;       // frames shown in the wave overlay (slider range 60..600)
};



// ─────────────────────────────────────────────────────────────────────────────
//  Energy tab: layout + behaviour constants
//  Layout is a single row of full-height cards. Fixed cards keep their width;
//  History and Cells share whatever is left (55 / 45). The Constants card is
//  dropped when the panel is too narrow to keep History and Cells usable.
// ─────────────────────────────────────────────────────────────────────────────
static constexpr float k_en_gauges_w = 150.f;
static constexpr float k_en_budget_w = 200.f;
static constexpr float k_en_feed_w = 150.f;
static constexpr float k_en_consts_w = 210.f;
static constexpr float k_en_history_min_w = 340.f;
static constexpr float k_en_cells_min_w = 260.f;
static constexpr float k_en_history_share = 0.55f;

static constexpr float k_cell_card_w = 112.f;   // widened so "Cell 12" + the state badge fit
static constexpr float k_cell_card_h = 42.f;
static constexpr float k_cell_card_gap = 4.f;
static constexpr float k_strip_block = 18.f;
static constexpr int   k_strip_auto_threshold = 24;   // "Auto" view switches to the heat-strip above this many cells

static constexpr float k_starve_frac = 0.15f;   // energy below this fraction of max  -> Starving
static constexpr float k_damaged_frac = 0.30f;   // integrity below this fraction      -> Damaged

static constexpr int   k_energy_windows[] = { 300, 1000, 3000 };   // history window, in ticks
static constexpr int   k_growth_windows[] = { 300, 1000, 3000, 0 };   // Growth tab history window, in ticks; 0 = all recorded, projected out to the plateau
static constexpr int   k_trend_window = 120;     // samples used for slope / trend arrows / ETAs
static constexpr float k_trend_eps = 0.003f;  // |change per 100 ticks| (fraction of max) below which a trend reads as flat

// Is the InjectProtozoa amount added to the organism total (false) or to every cell (true)?
// Only affects the "after inject" preview in the Feed card; verify against the handler.
static constexpr bool  k_inject_is_per_cell = false;

// Sentinel for "nothing selected" in the ID-based selection keys.
static constexpr uint32_t k_no_key = 0xFFFFFFFFu;

// Instantaneous organism energy numbers, shared by all Energy-tab cards.
// Fractions are relative to the organism maximum (0..1).
struct EnergyStats
{
	int   cell_count = 0;
	float fill_fraction[EnergyHistory::gauge_count] = {};     // energy, nutrients, integrity
	float repro_threshold_fraction[EnergyHistory::gauge_count] = {};     // reproduction threshold as a fraction of organism max
	float slope_per_tick[EnergyHistory::gauge_count] = {};     // measured change per tick (fraction), from EnergyHistory
	float total_integrity = 0.f, max_integrity = 0.f;
	float net_energy_delta = 0.f, net_integrity_delta = 0.f;                    // sum of per-cell delta_energy / delta_integrity
	float cell_energy_min = 0.f, cell_energy_mean = 0.f, cell_energy_max = 0.f; // per-cell energy fractions
};

inline static constexpr ImVec4 friction_wave_col = { 1.00f, 0.65f, 0.25f, 1.f };
inline static constexpr ImVec4 extension_wave_col = { 0.85f, 0.45f, 1.00f, 1.f };
inline static constexpr float  no_actual_value = std::numeric_limits<float>::quiet_NaN();


// ─────────────────────────────────────────────────────────────────────────────
//  Internal helpers
// ─────────────────────────────────────────────────────────────────────────────

// Hard cap on sinwave buffer to prevent OOM when frequency is near zero.
static constexpr int k_max_wave_buf = 2048;


inline static constexpr ImVec4 selector_color = { 0.2f, 0.2f, 0.8f, 1.0f };
inline static constexpr ImVec2 spring_cell_box_size = { 300.f, -1.f };

// One genetic sine parameter: its current value, valid range, display format,
// and the SimCommand type that updates it.
struct WaveParam
{
	float       value;
	float       min;
	float       max;
	const char* fmt;
	CommandType type;
};


// What the Energy tab's Feed card injects.
enum class FeedMode : uint8_t { Energy, Nutrients };

// Which sub-tab of the cell detail view is open; decides what the right-hand panel shows.
enum class CellDetailTab : uint8_t { Cell, Body, Growth, Death };

// A WaveParam read straight from a gene of a cell or tendon genome.
template <size_t Gene, typename Genome>
[[nodiscard]] WaveParam wave_param(const Genome& genome, const char* fmt, const CommandType type)
{
	const Range limits = genome.template limits<Gene>();
	return { genome.template get<Gene>(), limits.min, limits.max, fmt, type };
}

class OrganismTab : public ITab
{
public:
	const char* label() const override { return "Organism"; }
	void        draw(const SimSnapshot& snap, UiContext& ctx)   override;

	void clear_selection(UiContext& ctx);

private:
	// ── Selection ─────────────────────────────────────────────────────────
	// Selection is stored by ID (the *_key_ fields). The *_idx_ fields are tracker
	// indices that rebuild_ordering() re-resolves from the keys at the start of every frame.
	int      m_history_organism_id_ = -1;                // energy-history organism tracking (record_energy_history)
	int      m_sel_org_id_ = -1;             // organism the keys below belong to
	int      m_sel_cell_idx_ = 0;
	int      m_sel_spring_idx_ = 0;
	bool     m_sel_is_spring_ = false;
	uint32_t m_sel_cell_key_ = k_no_key;
	uint32_t m_sel_spring_key_ = k_no_key;
	uint32_t m_pushed_highlight_ = k_no_key; // last cell ID sent to the world for the white circle
	float    m_mutation_strength_ = 0.2f;   // strength used by "Apply Mutation"

	// Sorted-by-ID views of the tracker, rebuilt every frame.
	//   m_cell_order_[k] = tracker index of the k-th cell (k is the displayed "Cell k")
	//   m_cell_rank_[i]  = relative number of the cell at tracker index i
	std::vector<int>      m_cell_order_, m_cell_rank_;
	std::vector<int>      m_spring_order_, m_spring_rank_;
	std::vector<uint32_t> m_sorted_cell_keys_;   // cell IDs in sorted order, for lookup by absolute ID
	std::vector<uint32_t> m_sorted_spring_keys_;   // spring IDs in sorted order

	int  m_wave_cycles_ = 8;   // number of full periods shown in the sinwave graph

	// ── Feed state (owned here, shared by Energy tab) ─────────────────────
	FeedMode m_feed_mode_ = FeedMode::Energy;
	int   cell_selection_mode = 0;
	float m_feed_amount_ = 50.f;

	// -- Genome state
	GenesTabState m_genes_;

	// ── Energy tab state ──────────────────────────────────────────────────
	EnergyHistory m_energy_history_;
	long long     m_history_last_clock_ = -1;   // last cells[0].internal_clock_ seen
	float         m_history_tick_ = 0.f;        // monotonic tick counter built from clock deltas
	int   m_energy_window_ = 1;              // index into k_energy_windows
	bool  m_show_series_[4] = { true, true, true, true };   // NRG, NUT, INT, per-cell band
	int   m_cell_sort_ = 0;                  // 0 index, 1 energy (low), 2 integrity (low), 3 food (high)
	int   m_cell_view_ = 0;                  // 0 auto, 1 cards, 2 heat-strip
	int   m_strip_metric_ = 0;               // 0 energy, 1 nutrients, 2 integrity

	// ── Growth sub-tab state ──────────────────────────────────────────────
	GrowthHistory m_growth_history_;         // samples of the selected cell only, see record_growth_history()
	int           m_growth_window_ = 1;      // index into k_growth_windows
	DeathHistory  m_death_history_;        // vitals of the selected cell only, see record_death_history()


	// ── ID helpers ────────────────────────────────────────────────────────
	static uint32_t cell_key(const Cell& c) { return c.id_; }   // switch to body_id_ if springs reference that
	static uint32_t spring_key(const Tendon& s) { return static_cast<uint32_t>(s.id_); }
	void rebuild_ordering(const ProtozoaTracker& t);
	void sync_selection(UiContext& ctx, const ProtozoaTracker& t);
	void push_highlight(UiContext& ctx, uint32_t key);
	int  relative_cell_index(uint32_t abs_id) const;   // -1 if the cell is not in this organism

	// ── Drawing ───────────────────────────────────────────────────────────
	void draw_overview(const SimSnapshot& snap, UiContext& ctx, const ProtozoaTracker& protozoa);
	void draw_debug_overlays(const SimSnapshot& snap, UiContext& ctx);
	static void draw_no_selection();
	void draw_organism_tabs(const SimSnapshot& snap, UiContext& ctx, const ProtozoaTracker& organism);
	void draw_cells_springs_tab(UiContext& ctx, const ProtozoaTracker& organism);
	void draw_entity_list(const ProtozoaTracker& organism);          // the cell / spring picker on the left of the tab
	void draw_mutation_controls(const SimSnapshot& snap, UiContext& ctx, const ProtozoaTracker& protozoa);

	void draw_genes_tab(UiContext& ctx, const ProtozoaTracker& protozoa);

	void draw_wave_panel(UiContext& ctx, const char* child_id, const char* description,
		double now, int idx, const char* value_label, float actual_value, ImVec4 col,
		const WaveParam& amplitude, const WaveParam& frequency,
		const WaveParam& offset, const WaveParam& vertical_shift, const float live_phase = std::numeric_limits<float>::quiet_NaN());

	void draw_cell_detail(UiContext& ctx, const Cell& c, const Body& body);
	CellDetailTab draw_cell_detail_stats(UiContext& ctx, const Cell& c, const Body& body);   // left panel; returns the open sub-tab
	void draw_cell_friction_panel(UiContext& ctx, const Cell& c);                            // right panel for the Cell and Body sub-tabs
	void draw_spring_detail(UiContext& ctx, const Tendon& s, int spring_rel);
	void draw_energy_tab(UiContext& ctx, const SimSnapshot& snap);
	void record_energy_history(const SimSnapshot& snap);   // called every frame from draw(), whatever tab is open
	void draw_energy_gauges(const EnergyStats& st, const ProtozoaTracker& t);
	void draw_energy_history(const EnergyStats& st, float w);
	void draw_energy_budget(const EnergyStats& st, const ProtozoaTracker& t, bool constants_in_tooltip);
	void draw_energy_cells(const ProtozoaTracker& t, float w);
	void draw_energy_feed(UiContext& ctx, const EnergyStats& st, const ProtozoaTracker& t);
	static void draw_energy_constants();
	void Brain();

	void draw_cell_detail_cell_tab(const Cell& c);
	void draw_cell_detail_body_tab(UiContext& ctx, const Cell& c, const Body& body);
	void draw_cell_detail_growth_tab(const Cell& c, const Body& body);
	void draw_growth_panel(const Cell& c, const Body& body);                   // right-hand plots, shown instead of the friction wave
	void record_growth_history(const ProtozoaTracker& tracker);                // called every frame from draw(), whatever tab is open

	void draw_cell_detail_death_tab(const Cell& c);
	void draw_death_panel(const Cell& c);                                      // right-hand plots, shown instead of the friction wave
	void record_death_history(const ProtozoaTracker& tracker);                 // called every frame from draw(), whatever tab is open
};