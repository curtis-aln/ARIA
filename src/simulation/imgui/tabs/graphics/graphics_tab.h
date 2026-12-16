#pragma once

#include "../../../../world/world_settings.h"
#include "../i_tab.h"
#include <simulation/context/sim_command.h>
#include <simulation/context/sim_snapshot.h>

class GraphicsTab : public ITab
{
public:
	const char* label() const override { return "Graphics"; }
	void        draw(const SimSnapshot& snap, UiContext& ctx)   override;

private:
	void draw_scene_subtab(UiContext& ctx);
	void draw_optics_subtab();

	void draw_cell_look_panel(float w, float h);
	void draw_soft_body_panel(float w, float h);
	void draw_background_panel(UiContext& ctx, float w, float h);
	void draw_microscope_panel(float w, float h);
	void draw_lens_panel(float w, float h);
};