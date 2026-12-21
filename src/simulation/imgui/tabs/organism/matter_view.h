#pragma once
#include <simulation/context/sim_snapshot.h>
#include <vector>

class MatterView
{
public:
	void draw(const SimSnapshot& snap);

private:
	void record(const CellMatter& matter, const Body& body, int id);

	// size history of the selected matter (sampled while this view is open)
	int m_history_id_ = -1;
	std::vector<float> m_ages_, m_masses_, m_radii_;
};