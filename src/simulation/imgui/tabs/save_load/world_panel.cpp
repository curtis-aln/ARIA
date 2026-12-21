#include "world_panel.h"
#include "../organism/organism_ui.h"
#include <imgui.h>
#include <algorithm>
#include <cctype>

namespace fs = std::filesystem;
using namespace org_ui;

namespace
{
	const fs::path& world_dir()
	{
		static const fs::path dir = fs::path(PROJECT_ROOT) / "saves" / "worlds";
		return dir;
	}

	fs::path file_for(const std::string& name) { return world_dir() / (name + ".aria"); }

	bool valid_name(const std::string& name)
	{
		return !name.empty() && std::all_of(name.begin(), name.end(), [](const unsigned char c)
			{ return std::isalnum(c) || c == ' ' || c == '-' || c == '_'; });
	}

	void send(UiContext& ctx, const CommandType type, const std::string& name)
	{
		SimCommand cmd{ .section = CommandSection::WorldEvent, .type = type };
		cmd.path = file_for(name).string();
		ctx.push(std::move(cmd));
	}

	// Yes / No modal; true on the frame Yes is pressed.
	bool confirm(const char* id, const char* text)
	{
		if (!ImGui::BeginPopupModal(id, nullptr, ImGuiWindowFlags_AlwaysAutoResize))
			return false;
		ImGui::TextUnformatted(text);
		const bool yes = ImGui::Button("Yes");
		ImGui::SameLine();
		if (ImGui::Button("Cancel") || yes)
			ImGui::CloseCurrentPopup();
		ImGui::EndPopup();
		return yes;
	}
}

void WorldPanel::refresh()
{
	m_names_.clear();
	std::error_code ec;
	for (const auto& file : fs::directory_iterator(world_dir(), ec))
		if (file.path().extension() == ".aria")
			m_names_.push_back(file.path().stem().string());
	std::sort(m_names_.begin(), m_names_.end());
	const bool still_there = std::find(m_names_.begin(), m_names_.end(), m_selected_) != m_names_.end();
	select(still_there ? m_selected_ : std::string{});
}

void WorldPanel::select(const std::string& name)
{
	m_selected_ = name;
	m_info_ = name.empty() ? std::nullopt : WorldSerializer::peek(file_for(name));
}

void WorldPanel::draw_preview(const float size) const
{
	const ImVec2 p0 = ImGui::GetCursorScreenPos();
	ImGui::Dummy({ size, size });
	ImDrawList* dl = ImGui::GetWindowDrawList();

	const float r = size * 0.5f - 2.f;
	const ImVec2 c = { p0.x + size * 0.5f, p0.y + size * 0.5f };
	dl->AddCircleFilled(c, r, IM_COL32(16, 18, 24, 255), 64);
	dl->AddCircle(c, r, IM_COL32(255, 255, 255, 60), 64);

	const float scale = r / std::max(m_info_->radius, 1.f);
	for (const WorldPoint& p : m_info_->points)
	{
		const ImVec2 at = { c.x + (p.x - m_info_->radius) * scale, c.y + (p.y - m_info_->radius) * scale };
		dl->AddRectFilled({ at.x - 1.f, at.y - 1.f }, { at.x + 1.f, at.y + 1.f },
			p.is_cell ? IM_COL32(90, 190, 240, 255) : IM_COL32(90, 220, 110, 160));
	}
}

void WorldPanel::draw(UiContext& ctx)
{
	if (const int done = WorldSerializer::done; done != m_seen_done_)
	{
		if (m_seen_done_ >= 0)
			m_status_ = WorldSerializer::last_ok ? "Done" : "Failed (see the console)";
		m_seen_done_ = done;
		refresh();
	}

	ImGui::SetNextItemWidth(220.f);
	ImGui::InputTextWithHint("##world_name", "world name", m_name_, sizeof m_name_);
	ImGui::SameLine();
	if (ImGui::Button("Save world"))
	{
		const std::string name = m_name_;
		if (!valid_name(name))
			m_status_ = "Use letters, numbers, spaces, - or _";
		else if (fs::exists(file_for(name)))
			m_status_ = "That name is already used";
		else
		{
			m_selected_ = name;
			m_status_ = "Saving...";
			send(ctx, CommandType::SaveWorld, name);
		}
	}
	ImGui::SameLine();
	if (ImGui::Button("Refresh"))
		refresh();
	ImGui::SameLine();
	ImGui::TextDisabled("%s", m_status_.c_str());

	ImGui::BeginChild("world_list", { 180.f, -1.f }, true);
	if (m_names_.empty())
		ImGui::TextDisabled("No saves yet");
	for (const std::string& name : m_names_)
		if (ImGui::Selectable(name.c_str(), name == m_selected_))
			select(name);
	ImGui::EndChild();

	ImGui::SameLine();
	if (m_info_)
	{
		draw_preview(std::max(120.f, ImGui::GetContentRegionAvail().y));
		ImGui::SameLine();
	}

	ImGui::BeginChild("world_details", { -1.f, -1.f }, false);
	if (m_selected_.empty() || std::find(m_names_.begin(), m_names_.end(), m_selected_) == m_names_.end())
		ImGui::TextDisabled("Click a save to see it");
	else
	{
		ImGui::TextUnformatted(m_selected_.c_str());
		ImGui::SameLine();
		ImGui::BeginDisabled(!m_info_);
		if (ImGui::SmallButton("Load"))
			ImGui::OpenPopup("Load world?");
		ImGui::EndDisabled();
		ImGui::SameLine();
		if (ImGui::SmallButton("Delete"))
			ImGui::OpenPopup("Delete world?");

		if (m_info_)
		{
			const WorldInfo& w = *m_info_;
			row_right("Iterations", "%lld", static_cast<long long>(w.iterations));
			row_right("Cells", "%u", w.cells);
			row_right("Springs", "%u", w.springs);
			row_right("Food", "%u", w.food);
			row_right("Cell matter", "%u", w.matter);
			row_right("World radius", "%.0f", w.radius);
		}
		else
			ImGui::TextDisabled("Unreadable, or saved by a different build");

		if (confirm("Load world?", "Replace the current world? Unsaved progress is lost."))
		{
			m_status_ = "Loading...";
			send(ctx, CommandType::LoadWorld, m_selected_);
		}
		if (confirm("Delete world?", "Delete this save? This can't be undone."))
		{
			std::error_code ec;
			fs::remove(file_for(m_selected_), ec);
			refresh();
		}
	}
	ImGui::EndChild();
}