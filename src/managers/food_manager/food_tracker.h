#pragma once

#include "../../entities/food/food.h"
#include "../../entities/body/body.h"


class FoodTracker
{
public:
	// Pass this to update_primitive() to mean "nothing is selected".
	static constexpr uint32_t invalid_food_id = std::numeric_limits<uint32_t>::max();

	// ---- selection ------------------------------------------------------------------------
	bool is_active = false;
	int  selected_id = -1;
	int  original_selected_food_id = -1;

	// ---- Food contents ----------------------------------------------------------------
	Food food;
	Body body; 


	FoodTracker() = default;


	// Rebuilds the organism from the selected cell and refreshes every statistic.
	void update_primitive(uint32_t selected_food_id, Food* selected_food, Body* selected_body)
	{
		if (selected_food_id == invalid_food_id)
		{
			deactivate();
			return;
		}

		// Detect a changed selection so velocity isn't computed against the previous organism.
		const bool changed = (selected_id != static_cast<int>(selected_food->id_));
		selected_id = static_cast<int>(selected_food->id_);

		food = *selected_food;
		body = *selected_body;

		is_active = true;
	}



	void deactivate()
	{
		is_active = false;
		selected_id = -1; // forces "changed" on the next selection so velocity resets
	}
};