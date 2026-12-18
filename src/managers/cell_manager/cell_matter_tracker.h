#pragma once

#include "../../entities/matter/CellMatter.h"
#include "../../entities/body/body.h"


class MatterTracker
{
public:
	// Pass this to update_primitive() to mean "nothing is selected".
	static constexpr uint32_t invalid_matter_id = std::numeric_limits<uint32_t>::max();

	// ---- selection ------------------------------------------------------------------------
	bool is_active = false;
	int  selected_id = -1;
	int  original_selected_matter_id = -1;

	// ---- Food contents ----------------------------------------------------------------
	CellMatter matter;
	Body body;


	MatterTracker() = default;


	// Rebuilds the organism from the selected cell and refreshes every statistic.
	void update_primitive(uint32_t selected_matter_id, CellMatter* selected_matter, Body* selected_body)
	{
		if (selected_matter_id == invalid_matter_id)
		{
			deactivate();
			return;
		}

		// Detect a changed selection so velocity isn't computed against the previous organism.
		const bool changed = (selected_id != static_cast<int>(selected_matter->id_));
		selected_id = static_cast<int>(selected_matter->id_);

		matter = *selected_matter;
		body = *selected_body;

		is_active = true;
	}



	void deactivate()
	{
		is_active = false;
		selected_id = -1; // forces "changed" on the next selection so velocity resets
	}
};