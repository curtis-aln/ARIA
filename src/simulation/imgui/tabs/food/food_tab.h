#pragma once
#include "../i_tab.h"
#include "../../../../Utils/pheromones/pheromone_grid.h"

class FoodTab : public ITab
{
public:
    const char* label() const override { return "Food"; }
    void        draw(const SimSnapshot& snap, UiContext& ctx)   override;

private:
    void draw_spawning(const SimSnapshot& snap, UiContext& ctx, float w, float h);
    void draw_growth(const SimSnapshot& snap, UiContext& ctx, float w, float h);
    void draw_motion(const SimSnapshot& snap, UiContext& ctx, float w, float h);
    void draw_pheromones(const SimSnapshot& snap, UiContext& ctx, float w, float h);
};