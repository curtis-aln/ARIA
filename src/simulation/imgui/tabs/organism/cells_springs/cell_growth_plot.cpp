// Cell detail: "Growth" sub-tab, right-hand panel (replaces the friction wave while the tab is open), plus the
// per-frame recorder that feeds it. Top plot: mass and ceiling, history then projection to the plateau.
// Bottom plot: how fast the ceiling rises per tick against how fast mass actually gains.
#include "growth_ui_common.h"
#include "../../../misc/plot_common.h"
#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstdio>

using namespace org_ui;
using namespace growth_ui;

namespace
{
	constexpr int    k_projection_points = 96;
	constexpr double k_min_span = 20.0;          // ticks; the x range never gets narrower than this
	constexpr float  k_max_projection = 20000.f; // ticks shown past "now" in the All view
	constexpr float  k_future_share = 0.25f;     // fixed windows show this fraction of the window as projection
	constexpr float  k_mass_plot_share = 0.60f;  // of the panel's free height

	// ── Visible slice of the recorded history ────────────────────────────────
	// Flat arrays inside the selected window, oldest first, in the layout ImPlot wants.
	struct VisibleGrowth
	{
		float           age[GrowthHistory::capacity];
		float           mass[GrowthHistory::capacity];
		float           ceiling[GrowthHistory::capacity];
		float           rate[GrowthHistory::capacity];
		float           gain[GrowthHistory::capacity];   // mass gained per tick since the previous sample (gain[0] is unused)
		growth::Limiter limiter[GrowthHistory::capacity];
		int             count = 0;

		float mass_ceiling_lo = FLT_MAX, mass_ceiling_hi = -FLT_MAX;   // y extent of the top plot
		float rate_hi = 0.f, gain_lo = 0.f, gain_hi = 0.f;             // y extent of the bottom plot
	};

	// window_ticks <= 0 means everything recorded.
	void gather_visible(const GrowthHistory& history, const float now, const float window_ticks, VisibleGrowth& out)
	{
		out.count = 0;
		out.mass_ceiling_lo = FLT_MAX;
		out.mass_ceiling_hi = -FLT_MAX;
		out.rate_hi = out.gain_lo = out.gain_hi = 0.f;
		if (history.empty())
			return;

		const int   total = history.size();
		const float oldest_visible = window_ticks > 0.f ? now - window_ticks : -FLT_MAX;

		int first = total - 1;
		while (first > 0 && history.at(first - 1).age >= oldest_visible)
			--first;

		for (int i = first; i < total; ++i, ++out.count)
		{
			const GrowthSample& sample = history.at(i);
			const int k = out.count;
			out.age[k] = sample.age;
			out.mass[k] = sample.mass;
			out.ceiling[k] = sample.ceiling;
			out.rate[k] = sample.rate;
			out.limiter[k] = sample.limiter;

			out.mass_ceiling_lo = std::min({ out.mass_ceiling_lo, sample.mass, sample.ceiling });
			out.mass_ceiling_hi = std::max({ out.mass_ceiling_hi, sample.mass, sample.ceiling });
			out.rate_hi = std::max(out.rate_hi, sample.rate);

			if (k > 0)
			{
				out.gain[k] = (sample.mass - out.mass[k - 1]) / (sample.age - out.age[k - 1]);
				out.gain_lo = std::min(out.gain_lo, out.gain[k]);
				out.gain_hi = std::max(out.gain_hi, out.gain[k]);
			}
		}
	}

	// ── Projection: where the schedule goes from the live state ──────────────
	struct Projection
	{
		float age[k_projection_points];
		float ceiling[k_projection_points];
		float rate[k_projection_points];
	};

	void fill_projection(const GrowthView& v, const float now, const float horizon_ticks, Projection& out)
	{
		for (int i = 0; i < k_projection_points; ++i)
		{
			const float ticks_ahead = horizon_ticks * static_cast<float>(i) / static_cast<float>(k_projection_points - 1);
			out.age[i] = now + ticks_ahead;
			out.ceiling[i] = v.ceiling + growth::ceiling_gain_after(v.rate, v.decay, ticks_ahead);
			out.rate[i] = growth::rate_after(v.rate, v.decay, ticks_ahead);
		}
	}

	// Both plots share one x range: first recorded sample (or now) to the end of the projection.
	struct XRange { double lo, hi; };

	XRange compute_x_range(const VisibleGrowth& data, const float now, const float horizon_ticks)
	{
		const double lo = data.count > 0 ? static_cast<double>(data.age[0]) : static_cast<double>(now);
		return { lo, std::max(static_cast<double>(now) + horizon_ticks, lo + k_min_span) };
	}

	// Snaps to the sample nearest the mouse, draws a guide line, and lists every recorded value.
	// Must be called inside an active BeginPlot / EndPlot pair.
	void draw_hover_readout(const VisibleGrowth& data, const float now)
	{
		const int nearest = nearest_sorted_index(data.count, ImPlot::GetPlotMousePos().x,
			[&](const int i) { return static_cast<double>(data.age[i]); });
		plot_vline("##hover", data.age[nearest], k_plot_hover_colour);

		ImGui::BeginTooltip();
		ImGui::TextDisabled("age %.0f  (%.0f ticks ago)", data.age[nearest], now - data.age[nearest]);
		ImGui::TextColored(col_mass, "mass     %.2f", data.mass[nearest]);
		ImGui::TextColored(col_ceiling, "ceiling  %.2f", data.ceiling[nearest]);
		ImGui::TextColored(col_ceiling, "rate     %.4f / tick", data.rate[nearest]);
		if (nearest > 0)
			ImGui::TextColored(col_mass, "gained   %.4f / tick", data.gain[nearest]);
		ImGui::TextColored(limiter_color(data.limiter[nearest]), "%s", limiter_name(data.limiter[nearest]));
		ImGui::EndTooltip();
	}

	// ── Top plot: mass and ceiling ───────────────────────────────────────────
	void draw_mass_plot(const GrowthView& v, const VisibleGrowth& data, const Projection& projection,
		const XRange& x, const float now, const float height)
	{
		const double last_projected = projection.ceiling[k_projection_points - 1];
		double lo = std::min({ static_cast<double>(data.mass_ceiling_lo), static_cast<double>(v.mass), static_cast<double>(v.ceiling) });
		double hi = std::max({ static_cast<double>(data.mass_ceiling_hi), static_cast<double>(v.mass), last_projected });
		const double margin = std::max(hi - lo, 1.0) * 0.06;
		lo -= margin;
		hi += margin;

		if (!ImPlot::BeginPlot("##growth_mass", { -1.f, height }, k_embedded_plot_flags))
			return;

		ImPlot::SetupAxes(nullptr, nullptr, ImPlotAxisFlags_NoTickMarks | ImPlotAxisFlags_NoTickLabels, ImPlotAxisFlags_NoTickMarks);
		ImPlot::SetupAxisLimits(ImAxis_X1, x.lo, x.hi, ImGuiCond_Always);
		ImPlot::SetupAxisLimits(ImAxis_Y1, lo, hi, ImGuiCond_Always);

		if (std::isfinite(v.plateau_mass))
			plot_hline("##plateau", x.lo, x.hi, v.plateau_mass, faded(col_ceiling, 0.25f));

		ImPlot::SetNextLineStyle(faded(col_ceiling, 0.50f), 1.5f);
		ImPlot::PlotLine("##projected", projection.age, projection.ceiling, k_projection_points);

		if (data.count > 1)
		{
			ImPlot::SetNextLineStyle(col_ceiling, 1.5f);
			ImPlot::PlotLine("##ceiling", data.age, data.ceiling, data.count);

			ImPlot::SetNextFillStyle(col_mass, 0.12f);
			ImPlot::PlotShaded("##mass_fill", data.age, data.mass, data.count, lo);
			ImPlot::SetNextLineStyle(col_mass, 2.f);
			ImPlot::PlotLine("##mass", data.age, data.mass, data.count);
		}

		plot_vline("##now", now, k_plot_now_colour);
		plot_dot("##ceiling_now", now, v.ceiling, col_ceiling);
		plot_dot("##mass_now", now, v.mass, col_mass);

		if (data.count > 0 && ImPlot::IsPlotHovered())
			draw_hover_readout(data, now);

		ImPlot::EndPlot();
	}

	// ── Bottom plot: ceiling rise per tick vs mass actually gained ───────────
	void draw_rate_plot(const GrowthView& v, const VisibleGrowth& data, const Projection& projection,
		const XRange& x, const float now)
	{
		const double top = std::max({ static_cast<double>(data.rate_hi), static_cast<double>(data.gain_hi),
			static_cast<double>(v.rate), 1e-3 }) * 1.15;
		const double bottom = std::min(0.0, static_cast<double>(data.gain_lo)) * 1.15;

		if (!ImPlot::BeginPlot("##growth_rate", { -1.f, -1.f }, k_embedded_plot_flags))
			return;

		ImPlot::SetupAxes(nullptr, nullptr, ImPlotAxisFlags_NoTickMarks, ImPlotAxisFlags_NoTickMarks);
		ImPlot::SetupAxisLimits(ImAxis_X1, x.lo, x.hi, ImGuiCond_Always);
		ImPlot::SetupAxisLimits(ImAxis_Y1, bottom, top, ImGuiCond_Always);

		if (v.rate_cap <= top)   // only drawn when it is on scale, i.e. actually close to binding
			plot_hline("##cap", x.lo, x.hi, v.rate_cap, k_plot_now_colour);

		ImPlot::SetNextLineStyle(faded(col_ceiling, 0.50f), 1.5f);
		ImPlot::PlotLine("##rate_projected", projection.age, projection.rate, k_projection_points);

		if (data.count > 1)
		{
			ImPlot::SetNextLineStyle(col_ceiling, 1.5f);
			ImPlot::PlotLine("##rate", data.age, data.rate, data.count);

			// gain[0] has no previous sample, so these start at index 1
			ImPlot::SetNextFillStyle(col_mass, 0.15f);
			ImPlot::PlotShaded("##gain_fill", data.age + 1, data.gain + 1, data.count - 1, 0.0);
			ImPlot::SetNextLineStyle(col_mass, 1.5f);
			ImPlot::PlotLine("##gain", data.age + 1, data.gain + 1, data.count - 1);
		}

		plot_vline("##now", now, k_plot_now_colour);
		ImPlot::EndPlot();
	}
}

// ─────────────────────────────────────────────────────────────────────────────
//  Recorder: runs every frame, whatever tab is open, for whichever cell is selected
// ─────────────────────────────────────────────────────────────────────────────
void OrganismTab::record_growth_history(const OrganismTracker& tracker)
{
	const int idx = m_sel_cell_idx_;
	if (idx < 0 || idx >= static_cast<int>(tracker.cells.size()) || idx >= static_cast<int>(tracker.bodies.size()))
		return;

	const Cell& cell = tracker.cells[idx];
	m_growth_history_.record(cell.id_, {
		static_cast<float>(cell.internal_clock_),
		tracker.bodies[idx].get_mass(),
		cell.get_mass_ceiling(),
		cell.get_growth_rate(),
		cell.last_growth().limiter });
}

// ─────────────────────────────────────────────────────────────────────────────
//  Panel: same footprint as the friction wave panel it replaces
// ─────────────────────────────────────────────────────────────────────────────
void OrganismTab::draw_growth_panel(const Cell& c, const Body& body)
{
	const GrowthView view = make_growth_view(c, body);
	const float now = static_cast<float>(c.internal_clock_);
	const int   window = k_growth_windows[m_growth_window_];
	const float horizon = window > 0
		? static_cast<float>(window) * k_future_share
		: std::min(view.ticks_to_plateau, k_max_projection);

	// Static because the buffers are large (history capacity x series count)
	static VisibleGrowth visible;
	static Projection projection;
	gather_visible(m_growth_history_, now, static_cast<float>(window), visible);
	fill_projection(view, now, horizon, projection);
	const XRange x_range = compute_x_range(visible, now, horizon);

	const PlotPanel panel("CL_growth_plot");

	ImGui::TextDisabled("Growth  mass vs ceiling");
	ImGui::SameLine(ImGui::GetWindowWidth() - k_window_combo_w - ImGui::GetStyle().WindowPadding.x);
	draw_window_combo(m_growth_window_, k_growth_windows);
	draw_legend({ { "mass", col_mass },{ "ceiling", col_ceiling },{ "projected", faded(col_ceiling, 0.55f) } },
		"(solid = recorded while selected)");

	const float mass_plot_height = upper_plot_height(k_mass_plot_share);
	if (ImPlot::BeginAlignedPlots("##growth_plots"))
	{
		draw_mass_plot(view, visible, projection, x_range, now, mass_plot_height);

		char cap_note[24];
		std::snprintf(cap_note, sizeof cap_note, "rate cap %.2f", view.rate_cap);
		draw_legend({ { "gained / tick", col_mass },{ "ceiling rise / tick", col_ceiling } }, cap_note);

		draw_rate_plot(view, visible, projection, x_range, now);
		ImPlot::EndAlignedPlots();
	}
}