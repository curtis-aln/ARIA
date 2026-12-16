#include "microscope_ui.h"

#include <imgui.h>

#include "ui_common.h"
#include "../backdrop/backdrop_settings.h"


using microscope_ui::tip;

namespace
{
	void slider(const char* label, float* value, const float low, const float high, const char* tooltip)
	{
		ImGui::SliderFloat(label, value, low, high);
		ImGui::SetItemTooltip("%s", tooltip);
	}

	void draw_medium_controls()
	{
		using S = BackdropSettings;
		ImGui::SeparatorText("Medium");
		slider("Patchiness", &S::patchiness, 0.f, 1.f, "0 scatters particles evenly. Higher gives clumps, streaks and empty water.");
		slider("Patch size", &S::patch_scale, 1.f, 20.f, "Size of the clumps, in tiles.");
		slider("Dark objects", &S::dark_objects, 0.f, 1.f, "Share of debris, bodies and threads that block light instead of glowing. Most visible over lighter backgrounds and over the glow of layers behind them.");
	}

	void draw_motion_controls()
	{
		using S = BackdropSettings;
		ImGui::SeparatorText("Motion");
		slider("Jitter", &S::jitter, 0.f, 3.f, "Brownian shaking. The smallest particles shake the most.");
		slider("Flow shear", &S::flow_shear, 0.f, 1.f, "0: every layer drifts the same way. Higher: layers flow in different directions and speeds.");
		slider("Currents", &S::flow_swirl, 0.f, 1.f, "Slow currents that carry neighbouring particles together.");
		ImGui::Checkbox("Threads follow flow", &S::align_to_flow);
		ImGui::SetItemTooltip("Thread-like particles point along the current instead of spinning slowly.");
	}

	void draw_instrument_controls()
	{
		using S = BackdropSettings;
		ImGui::SeparatorText("Instrument");
		slider("Lens dirt", &S::lens_dirt, 0.f, 2.f, "Dust rings, smudges and hairs on the lens. They stay fixed to the screen.");
		slider("Vignette", &S::vignette, 0.f, 1.f, "Darker corners and slightly uneven illumination.");
	}
}


inline void draw_backdrop_extra_ui()
{
	draw_medium_controls();
	draw_motion_controls();
	draw_instrument_controls();
}

void draw_backdrop_ui()
{
	using S = BackdropSettings;
	ImGui::SeparatorText("Depth backdrop");

	ImGui::Checkbox("Enabled##backdrop", &S::enabled);
	tip("Parallax layers of drifting microscopic debris behind the world.");

	ImGui::BeginDisabled(!S::enabled);
	ImGui::Checkbox("Foreground##backdrop", &S::foreground);
	tip("Very faint, out of focus particles that pass in front of the world.");
	ImGui::SameLine();
	ImGui::Checkbox("Animate##backdrop", &S::animate);
	tip("Drift, wander, breathing and the slow colour tide. Off freezes the backdrop.");

	ImGui::SetNextItemWidth(-1.f);
	ImGui::SliderFloat("##backdrop_intensity", &S::intensity, 0.f, 2.5f, "Intensity %.2f");
	ImGui::SetNextItemWidth(-1.f);
	ImGui::SliderFloat("##backdrop_density", &S::density, 0.25f, 2.f, "Density %.2f");
	ImGui::SetNextItemWidth(-1.f);
	ImGui::SliderFloat("##backdrop_drift", &S::drift_speed, 0.f, 3.f, "Drift speed %.2f");
	ImGui::SetNextItemWidth(-1.f);
	ImGui::SliderFloat("##backdrop_parallax", &S::parallax, 0.f, 1.2f, "Parallax %.2f");
	tip("How much slower the far layers pan than the world. 0 makes the backdrop flat.");
	ImGui::EndDisabled();

	draw_backdrop_extra_ui();
}



