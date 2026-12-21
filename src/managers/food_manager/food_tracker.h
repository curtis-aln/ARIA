#pragma once

#include "../../entities/food/food.h"
#include "../../entities/body/body.h"

class FoodTracker
{
public:
	// Pass this to update_primitive() to mean "nothing is selected".
	static constexpr int invalid_food_id = -1;

	bool is_active = false;
	int  selected_id = invalid_food_id;

	Food food;
	Body body;

	// Copies the selected food into the tracker, or deactivates it.
	void update_primitive(const int id, const Food* selected_food, const Body* selected_body)
	{
		if (id == invalid_food_id || !selected_food || !selected_body)
		{
			deactivate();
			return;
		}

		selected_id = id;
		food = *selected_food;
		body = *selected_body;
		is_active = true;
	}

	void deactivate()
	{
		is_active = false;
		selected_id = invalid_food_id;
	}
};