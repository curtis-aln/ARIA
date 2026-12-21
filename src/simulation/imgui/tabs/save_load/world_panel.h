#pragma once
#include <persistence/world_serializer.h>
#include <simulation/context/sim_command.h>
#include <optional>
#include <string>
#include <vector>

class WorldPanel
{
public:
	void draw(UiContext& ctx);

private:
	void refresh();
	void select(const std::string& name);
	void draw_preview(float size) const;

	std::vector<std::string> m_names_;
	std::string m_selected_;
	std::optional<WorldInfo> m_info_;
	char m_name_[48] = {};
	std::string m_status_;
	int m_seen_done_ = -1;
};