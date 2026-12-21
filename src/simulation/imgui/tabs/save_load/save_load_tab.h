#pragma once
#include "../i_tab.h"
#include <simulation/context/sim_snapshot.h>
#include <string>
#include <vector>

class SaveLoadTab : public ITab
{
public:
	const char* label() const override { return "Save / Load"; }
	void draw(const SimSnapshot& snap, UiContext& ctx) override;

private:
	struct Entry { std::string name; int cells = 0, springs = 0; bool valid = false; };

	void refresh();
	void draw_organisms(const SimSnapshot& snap);

	std::vector<Entry> m_entries_;
	bool m_dirty_ = true;
	char m_name_[48] = {};
	std::string m_status_;
	std::string m_to_delete_;
};