#pragma once
#include <simulation/context/sim_snapshot.h>
#include <vector>

class FoodView
{
public:
	void draw(const SimSnapshot& snap);

private:
	void record(const Food& food, int id);

	// nutrient history of the selected food (sampled while this view is open)
	int m_history_id_ = -1;
	std::vector<float> m_ages_, m_nutrients_;
};