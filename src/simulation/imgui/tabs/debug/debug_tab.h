#pragma once

#include "../../../../world/world_settings.h"
#include "../i_tab.h"
#include <simulation/context/sim_command.h>
#include <simulation/context/sim_snapshot.h>

class DebugTab : public ITab
{
public:
	const char* label() const override { return "Debug"; }
	void        draw(const SimSnapshot& snap, ImGuiContext& ctx)   override;

private:
	void draw_damage_panel(const SimSnapshot& snap, ImGuiContext& ctx, float w, float h);
	void draw_energy_panel(const SimSnapshot& snap, ImGuiContext& ctx, float w, float h);
	void draw_cognition_panel(const SimSnapshot& snap, ImGuiContext& ctx, float w, float h);
	void draw_background_panel(float w, float h);

	void draw_cell_matter_settings(const SimSnapshot& snap, ImGuiContext& ctx);
};