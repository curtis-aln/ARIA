#pragma once
#include "../i_tab.h"
#include "world_panel.h"
#include <persistence/organism_blueprint.h>
#include <simulation/context/sim_snapshot.h>
#include <optional>
#include <string>
#include <vector>

class SaveLoadTab : public ITab
{
public:
	const char* label() const override { return "Save / Load"; }
	void draw(const SimSnapshot& snap, UiContext& ctx) override;

private:
	void refresh();
	void select(const std::string& name);
	void draw_organisms(const SimSnapshot& snap);
	void draw_save_bar(const SimSnapshot& snap);
	void draw_list();
	void draw_preview(float size) const;
	void draw_details();
	void draw_delete_popup();

	std::vector<std::string> m_names_;
	std::string m_selected_;
	std::optional<OrganismBlueprint> m_preview_;   // empty if the selected file is unreadable
	std::string m_saved_at_;

	bool m_dirty_ = true;
	bool m_ask_delete_ = false;
	char m_name_[48] = {};
	std::string m_status_;
	WorldPanel m_worlds_;
};