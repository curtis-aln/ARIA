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
	void draw_cell_ui_look(const SimSnapshot& snap, UiContext& ctx, float w, float h);
	void draw_background_pannel(const SimSnapshot& snap, UiContext& ctx, float w, float h);
	void draw_3(const SimSnapshot& snap, UiContext& ctx, float w, float h);
	void draw_4(const SimSnapshot& snap, UiContext& ctx, float w, float h);
};