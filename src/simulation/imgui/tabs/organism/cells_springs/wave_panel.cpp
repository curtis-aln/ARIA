// The wave panel shown beside the Cell / Body and Spring detail views: the genome's sine wave drawn exactly as
// the sim evaluates it, the live value on top of it, and sliders for the four wave genes.
#include "../organism_tab.h"
#include "../../graphs/plot_utils.h"
#include "../../../misc/plot_common.h"
#include <algorithm>
#include <cmath>
#include <numbers>

using namespace org_ui;

namespace
{
	constexpr int    k_wave_samples = 512;
	constexpr double k_max_span = 100000.0;   // ticks; used when the frequency is ~0
	constexpr double k_wave_y_margin = 0.06;
	constexpr float  k_wave_plot_height = 80.f;

	// amplitude * sin(frequency * t + phase) + shift, with the same float maths and fast_sin as
	// Cell::calculate_sin_output / the tendon rest length. Values outside [0, 1] are clamped by the sim.
	struct WaveModel
	{
		float amplitude, frequency, phase, shift;

		[[nodiscard]] double raw_at(const double t) const
		{
			return static_cast<double>(shift + amplitude * fast_sin(frequency * static_cast<float>(t) + phase));
		}
		[[nodiscard]] double at(const double t) const { return std::clamp(raw_at(t), 0.0, 1.0); }
		[[nodiscard]] double period() const { return std::abs(frequency) > 1e-9f ? 2.0 * std::numbers::pi / std::abs(frequency) : k_max_span; }
		[[nodiscard]] double raw_low() const { return shift - std::abs(amplitude); }
		[[nodiscard]] double raw_high() const { return shift + std::abs(amplitude); }
		[[nodiscard]] bool   clipped() const { return raw_high() > 1.0 || raw_low() < 0.0; }
	};

	// The wave sampled over `cycles` full periods, windowed around "now" (never before birth).
	struct WaveCurve
	{
		double x[k_wave_samples], clamped[k_wave_samples], raw[k_wave_samples];
		double x_min, x_max;

		WaveCurve(const WaveModel& wave, const double now, const int cycles)
		{
			const double span = std::min(wave.period() * cycles, k_max_span);   // exact period, so N cycles is exactly N cycles
			x_min = std::max(0.0, now - span * 0.5);
			x_max = x_min + span;
			for (int i = 0; i < k_wave_samples; ++i)
			{
				x[i] = x_min + span * i / (k_wave_samples - 1);
				raw[i] = wave.raw_at(x[i]);
				clamped[i] = std::clamp(raw[i], 0.0, 1.0);
			}
		}
	};

	// "Now": model value as a ring, the real value (when known) as a dot.
	void draw_wave_plot(const WaveModel& wave, const WaveCurve& curve, const double now, const double actual_value, const ImVec4& col, const bool is_grip)
	{
		if (!ImPlot::BeginPlot("##wave", { -1.f, k_wave_plot_height }, k_embedded_plot_flags))
			return;

		static constexpr double y_ticks[] = { 0.0, 0.5, 1.0 };
		static constexpr const char* grip_labels[] = { "Min grip", "0.5", "Max grip" };
		static constexpr const char* length_labels[] = { "Min len", "0.5", "Max len" };

		ImPlot::SetupAxes(nullptr, nullptr, ImPlotAxisFlags_NoTickMarks, ImPlotAxisFlags_NoTickMarks);
		ImPlot::SetupAxisLimits(ImAxis_X1, curve.x_min, curve.x_max, ImGuiCond_Always);
		ImPlot::SetupAxisLimits(ImAxis_Y1, -k_wave_y_margin, 1.0 + k_wave_y_margin, ImGuiCond_Always);
		ImPlot::SetupAxisTicks(ImAxis_Y1, y_ticks, 3, is_grip ? grip_labels : length_labels);

		const double band_x[2] = { curve.x_min, curve.x_max }, band_y[2] = { 1.0, 1.0 };   // the valid [0, 1] band
		ImPlot::SetNextFillStyle({ 1.f, 1.f, 1.f, 1.f }, 0.04f);
		ImPlot::PlotShaded("##valid", band_x, band_y, 2, 0.0);

		if (wave.clipped())   // faint unclamped wave, only when the clamp is actually cutting it
		{
			ImPlot::SetNextLineStyle(faded(col, 0.30f), 1.f);
			ImPlot::PlotLine("##raw", curve.x, curve.raw, k_wave_samples);
		}

		ImPlot::SetNextFillStyle(col, 0.12f);
		ImPlot::PlotShaded("##fill", curve.x, curve.clamped, k_wave_samples, 0.0);
		ImPlot::SetNextLineStyle(col, 2.f);
		ImPlot::PlotLine("##curve", curve.x, curve.clamped, k_wave_samples);

		plot_vline("##now", now, k_plot_now_colour);
		const double model_y = wave.at(now);
		if (std::isnan(actual_value))
			plot_dot("##model", now, model_y, { 1.f, 1.f, 1.f, 1.f }, 5.f);
		else
		{
			ImPlot::SetNextMarkerStyle(ImPlotMarker_Circle, 8.f, { 0.f, 0.f, 0.f, 0.f }, 1.5f, { 1.f, 1.f, 1.f, 0.9f });
			ImPlot::PlotScatter("##model", &now, &model_y, 1);
			plot_dot("##actual", now, actual_value, col);
		}
		ImPlot::EndPlot();
	}

	void draw_wave_readout(const WaveModel& wave, const double now, const char* value_label, const double actual_value, const ImVec4& col)
	{
		const double model_value = wave.at(now);
		ImGui::TextDisabled("tick %.0f  period %.1f", now, wave.period());
		ImGui::SameLine(0.f, 14.f);
		ImGui::TextColored(col, "%s", value_label);
		ImGui::SameLine();

		if (std::isnan(actual_value))
		{
			ImGui::Text("%.4f (model)", model_value);
			return;
		}

		const bool mismatch = std::abs(actual_value - model_value) > 1e-3;   // tolerance: the real value is read a tick either side of our clock
		ImGui::Text("%.4f", actual_value);
		ImGui::SameLine(0.f, 10.f);
		if (mismatch) ImGui::TextColored(k_en_col_bad, "model %.4f MISMATCH", model_value);
		else          ImGui::TextDisabled("model %.4f", model_value);
		colored_bar(static_cast<float>(actual_value), col, "", { -1.f, 4.f });
	}

	// The four wave genes as a 2x2 grid of command sliders.
	void draw_wave_sliders(UiContext& ctx, const int target_idx, const WaveParam(&params)[4])
	{
		const float half = (ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x) * 0.5f;
		for (int i = 0; i < 4; ++i)
		{
			if (i % 2)
				ImGui::SameLine();
			const WaveParam& p = params[i];
			ITab::cmd_slider_float_at(ctx, CommandSection::CellManagerEvent, target_idx, p.value, p.min, p.max, p.fmt, p.type, half);
		}
	}
}

// `actual_value` is NaN when the real value is not available (see no_actual_value). `idx` identifies the cell or tendon the sliders edit.
void OrganismTab::draw_wave_panel(UiContext& ctx, const char* child_id, const char* description,
	const double now, const int idx, const char* value_label, const float actual_value, const ImVec4 col,
	const WaveParam& amplitude, const WaveParam& frequency,
	const WaveParam& offset, const WaveParam& vertical_shift, const float live_phase)
{
	WaveModel wave{ amplitude.value, frequency.value, offset.value, vertical_shift.value };
	if (!std::isnan(live_phase))   // anchor the curve to the sim's phase at "now"
		wave.phase += live_phase - wave.frequency * static_cast<float>(now);
	const WaveCurve curve(wave, now, m_wave_cycles_);

	const PlotPanel panel(child_id);
	ImGui::TextDisabled("%s", description);

	draw_wave_plot(wave, curve, now, actual_value, col, std::strcmp(value_label, "Friction") == 0);

	draw_wave_readout(wave, now, value_label, actual_value, col);

	ImGui::Spacing();
	ImGui::SetNextItemWidth(-1.f);
	ImGui::SliderInt("##cycles", &m_wave_cycles_, 1, 8, "Display cycles = %d");
	draw_wave_sliders(ctx, idx, { amplitude, frequency, offset, vertical_shift });
}