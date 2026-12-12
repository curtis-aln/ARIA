#pragma once

struct SimulationToggles
{
	bool  m_rendering_ = true; // whether to render the simulation (for debugging)

	// Imgui
	bool  hide_panels = false; // whether to hide ImGui panels (for recording clean screenshots)
};
