#include "save_load_tab.h"
#include <persistence/organism_blueprint.h>
#include <imgui.h>
#include <algorithm>
#include <cctype>

namespace fs = std::filesystem;

namespace
{
	const fs::path& organism_dir()
	{
		static const fs::path dir = fs::path(PROJECT_ROOT) / "saves" / "organisms";
		return dir;
	}

	fs::path file_for(const std::string& name) { return organism_dir() / (name + ".toml"); }

	bool valid_name(const std::string& name)
	{
		return !name.empty() && std::all_of(name.begin(), name.end(), [](const unsigned char c)
			{ return std::isalnum(c) || c == ' ' || c == '-' || c == '_'; });
	}
}

void SaveLoadTab::refresh()
{
	m_dirty_ = false;
	m_entries_.clear();
	std::error_code ec;
	for (const auto& file : fs::directory_iterator(organism_dir(), ec))
	{
		if (file.path().extension() != ".toml")
			continue;
		Entry e{ file.path().stem().string() };
		if (const auto bp = load_blueprint(file.path()))
			e = { e.name, static_cast<int>(bp->cells.size()), static_cast<int>(bp->springs.size()), true };
		m_entries_.push_back(e);
	}
	std::sort(m_entries_.begin(), m_entries_.end(), [](const Entry& a, const Entry& b) { return a.name < b.name; });
}

void SaveLoadTab::draw(const SimSnapshot& snap, UiContext&)
{
	if (m_dirty_)
		refresh();

	if (ImGui::BeginTabBar("##save_load"))
	{
		if (ImGui::BeginTabItem("Organisms")) { draw_organisms(snap); ImGui::EndTabItem(); }
		if (ImGui::BeginTabItem("Worlds")) { ImGui::TextDisabled("World saving comes later."); ImGui::EndTabItem(); }
		ImGui::EndTabBar();
	}
}

void SaveLoadTab::draw_organisms(const SimSnapshot& snap)
{
	const bool has_organism = snap.protozoa_tracker.selected_id != -1;

	ImGui::SetNextItemWidth(220.f);
	ImGui::InputTextWithHint("##name", "organism name", m_name_, sizeof m_name_);
	ImGui::SameLine();
	ImGui::BeginDisabled(!has_organism);
	if (ImGui::Button("Save selected"))
	{
		const std::string name = m_name_;
		if (!valid_name(name))
			m_status_ = "Use letters, numbers, spaces, - or _";
		else if (fs::exists(file_for(name)))
			m_status_ = "That name is already used";
		else
		{
			m_status_ = save_blueprint(make_blueprint(snap.protozoa_tracker), file_for(name)) ? "Saved" : "Save failed";
			m_dirty_ = true;
		}
	}
	ImGui::EndDisabled();
	ImGui::SameLine();
	if (ImGui::Button("Refresh"))
		m_dirty_ = true;
	ImGui::SameLine();
	ImGui::TextDisabled("%s", has_organism ? m_status_.c_str() : "Select an organism to save it");

	ImGui::BeginChild("saved_list");
	for (const Entry& e : m_entries_)
	{
		ImGui::PushID(e.name.c_str());
		if (ImGui::SmallButton("Delete"))
			m_to_delete_ = e.name;
		ImGui::SameLine();
		if (e.valid)
			ImGui::Text("%s   (%d cells, %d springs)", e.name.c_str(), e.cells, e.springs);
		else
			ImGui::TextDisabled("%s   (unreadable)", e.name.c_str());
		ImGui::PopID();
	}

	if (!m_to_delete_.empty())
		ImGui::OpenPopup("Delete save?");
	if (ImGui::BeginPopupModal("Delete save?", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
	{
		ImGui::Text("Delete \"%s\"? This can't be undone.", m_to_delete_.c_str());
		const bool yes = ImGui::Button("Delete");
		ImGui::SameLine();
		const bool no = ImGui::Button("Cancel");
		if (yes)
		{
			std::error_code ec;
			fs::remove(file_for(m_to_delete_), ec);
			m_dirty_ = true;
		}
		if (yes || no)
		{
			m_to_delete_.clear();
			ImGui::CloseCurrentPopup();
		}
		ImGui::EndPopup();
	}
	ImGui::EndChild();
}