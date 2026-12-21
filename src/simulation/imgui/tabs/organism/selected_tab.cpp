#include "selected_tab.h"
#include <simulation/context/sim_snapshot.h>

void SelectedTab::draw(const SimSnapshot& snap, UiContext& ctx)
{
	const SelectionKind kind = selection_kind(snap);
	if (kind == SelectionKind::Organism)
	{
		organism_.draw(snap, ctx);
		return;
	}

	organism_.clear_selection(ctx);

	if (kind == SelectionKind::Food)
		food_view_.draw(snap);

	else if (kind == SelectionKind::Matter)
		matter_view_.draw(snap);

	else
		ImGui::TextDisabled("Nothing selected - click a cell, food or matter");
}