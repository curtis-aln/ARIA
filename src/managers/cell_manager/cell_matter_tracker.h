#pragma once

#include "../../entities/matter/CellMatter.h"
#include "../../entities/body/body.h"

class MatterTracker
{
public:
	// Pass this to update_primitive() to mean "nothing is selected".
	static constexpr int invalid_matter_id = -1;

	bool is_active = false;
	int  selected_id = invalid_matter_id;

	CellMatter matter;
	Body body;

	// Copies the selected matter into the tracker, or deactivates it.
	void update_primitive(const int id, const CellMatter* selected_matter, const Body* selected_body)
	{
		if (id == invalid_matter_id || !selected_matter || !selected_body)
		{
			deactivate();
			return;
		}

		selected_id = id;
		matter = *selected_matter;
		body = *selected_body;
		is_active = true;
	}

	void deactivate()
	{
		is_active = false;
		selected_id = invalid_matter_id;
	}
};