#include "save_load_tab.h"
#include "../organism/organism_ui.h"
#include <entities/genome/gene_info.h>
#include <imgui.h>
#include <algorithm>
#include <cctype>
#include <chrono>
#include <format>

namespace fs = std::filesystem;
using namespace org_ui;

namespace
{
	constexpr float k_list_w = 180.f;
	constexpr float k_fallback_radius = 55.f;   // saves made before radius was recorded
	constexpr ImVec4 k_col_a = { 0.35f, 0.75f, 0.95f, 1.f };
	constexpr ImVec4 k_col_b = { 0.85f, 0.35f, 0.55f, 1.f };
	constexpr ImVec4 k_col_c = { 0.55f, 0.85f, 0.45f, 1.f };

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

	float radius_of(const BlueprintCell& c) { return c.radius > 0.f ? c.radius : k_fallback_radius; }

	// colour genes are stored 0..1 and map to 0..255
	ImU32 gene_color(const CellGenes& g, const size_t first, const int alpha)
	{
		const auto channel = [&](const size_t i)
			{
				return static_cast<int>(255.f * (g[i].value < 0.f ? 0.5f : std::min(g[i].value, 1.f)));
			};
		return IM_COL32(channel(first), channel(first + 1), channel(first + 2), alpha);
	}

	// Average and spread of each gene (skipping colour), as a share of the gene's range.
	template <size_t N, typename Item, typename Info>
	void gene_table(const char* id, const std::vector<Item>& items, std::array<GeneData, N> Item::* genes, const Info& info)
	{
		if (!ImGui::BeginTable(id, 3, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_ScrollY))
			return;
		ImGui::TableSetupScrollFreeze(0, 1);
		ImGui::TableSetupColumn("Gene");
		ImGui::TableSetupColumn("Average (% of range)");
		ImGui::TableSetupColumn("Min - max");
		ImGui::TableHeadersRow();

		for (size_t i = CellGenome::SharedCount; i < N; ++i)
		{
			float sum = 0.f, lo = 1.f, hi = 0.f;
			int count = 0;
			for (const Item& item : items)
			{
				const float v = (item.*genes)[i].value;
				if (v < 0.f)
					continue;
				sum += v;
				lo = std::min(lo, v);
				hi = std::max(hi, v);
				++count;
			}
			ImGui::TableNextRow();
			ImGui::TableNextColumn();
			ImGui::TextUnformatted(info[i].name);
			if (ImGui::IsItemHovered())
				ImGui::SetTooltip("%s", info[i].tip);
			ImGui::TableNextColumn();
			if (count == 0)
				continue;
			const float mean = sum / static_cast<float>(count);
			char text[16];
			std::snprintf(text, sizeof text, "%.0f%%", mean * 100.f);
			ImGui::ProgressBar(mean, { -1.f, ImGui::GetTextLineHeight() }, text);
			ImGui::TableNextColumn();
			ImGui::Text("%.0f - %.0f%%", lo * 100.f, hi * 100.f);
		}
		ImGui::EndTable();
	}
}

void SaveLoadTab::refresh()
{
	m_dirty_ = false;
	m_names_.clear();
	std::error_code ec;
	for (const auto& file : fs::directory_iterator(organism_dir(), ec))
		if (file.path().extension() == ".toml")
			m_names_.push_back(file.path().stem().string());
	std::sort(m_names_.begin(), m_names_.end());

	const bool still_there = std::find(m_names_.begin(), m_names_.end(), m_selected_) != m_names_.end();
	select(still_there ? m_selected_ : std::string{});
}

void SaveLoadTab::select(const std::string& name)
{
	m_selected_ = name;
	m_preview_.reset();
	m_saved_at_.clear();
	if (name.empty())
		return;

	m_preview_ = load_blueprint(file_for(name));
	std::error_code ec;
	const auto time = fs::last_write_time(file_for(name), ec);
	if (!ec)
		m_saved_at_ = std::format("{:%Y-%m-%d %H:%M}", std::chrono::floor<std::chrono::minutes>(time));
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
	draw_save_bar(snap);

	ImGui::BeginChild("saved_list", { k_list_w, -1.f }, true);
	draw_list();
	ImGui::EndChild();

	ImGui::SameLine();
	if (m_preview_)
	{
		const float size = std::max(120.f, ImGui::GetContentRegionAvail().y);
		draw_preview(size);
		ImGui::SameLine();
	}

	ImGui::BeginChild("details", { -1.f, -1.f }, false);
	draw_details();
	ImGui::EndChild();

	draw_delete_popup();
}

void SaveLoadTab::draw_save_bar(const SimSnapshot& snap)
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
		else if (save_blueprint(make_blueprint(snap.protozoa_tracker), file_for(name)))
		{
			m_status_ = "Saved";
			m_selected_ = name;
			m_dirty_ = true;
		}
		else
			m_status_ = "Save failed";
	}
	ImGui::EndDisabled();
	ImGui::SameLine();
	if (ImGui::Button("Refresh"))
		m_dirty_ = true;
	ImGui::SameLine();

	if (Placement::pending)
	{
		ImGui::Text("Click in the world to place");
		ImGui::SameLine();
		if (ImGui::SmallButton("Cancel"))
			Placement::pending.reset();
	}
	else
		ImGui::TextDisabled("%s", has_organism ? m_status_.c_str() : "Select an organism to save it");
}

void SaveLoadTab::draw_list()
{
	if (m_names_.empty())
		ImGui::TextDisabled("No saves yet");
	for (const std::string& name : m_names_)
		if (ImGui::Selectable(name.c_str(), name == m_selected_))
			select(name);
}

// Scaled drawing of the saved layout, in saved (adult) sizes.
void SaveLoadTab::draw_preview(const float size) const
{
	const OrganismBlueprint& bp = *m_preview_;
	const ImVec2 p0 = ImGui::GetCursorScreenPos();
	ImGui::InvisibleButton("##preview", { size, size });
	const bool hovered = ImGui::IsItemHovered();

	ImDrawList* dl = ImGui::GetWindowDrawList();
	dl->AddRectFilled(p0, { p0.x + size, p0.y + size }, IM_COL32(16, 18, 24, 255), 6.f);

	sf::Vector2f lo{ 1e30f, 1e30f }, hi{ -1e30f, -1e30f };
	for (const BlueprintCell& c : bp.cells)
	{
		const float r = radius_of(c);
		lo = { std::min(lo.x, c.offset.x - r), std::min(lo.y, c.offset.y - r) };
		hi = { std::max(hi.x, c.offset.x + r), std::max(hi.y, c.offset.y + r) };
	}
	const float scale = (size - 16.f) / std::max({ hi.x - lo.x, hi.y - lo.y, 1.f });
	const sf::Vector2f mid = (lo + hi) * 0.5f;
	const auto to_screen = [&](const sf::Vector2f p) -> ImVec2
		{
			return { p0.x + size * 0.5f + (p.x - mid.x) * scale, p0.y + size * 0.5f + (p.y - mid.y) * scale };
		};

	for (const BlueprintSpring& s : bp.springs)
		dl->AddLine(to_screen(bp.cells[s.a].offset), to_screen(bp.cells[s.b].offset), IM_COL32(200, 205, 220, 150), 2.f);

	for (size_t i = 0; i < bp.cells.size(); ++i)
	{
		const BlueprintCell& c = bp.cells[i];
		const ImVec2 at = to_screen(c.offset);
		const float r = radius_of(c) * scale;
		dl->AddCircleFilled(at, r, gene_color(c.genes, CellGenome::OuterR, 150));
		dl->AddCircleFilled(at, r * 0.55f, gene_color(c.genes, CellGenome::InnerR, 200));
		dl->AddCircle(at, r, IM_COL32(255, 255, 255, 60));

		const ImVec2 mouse = ImGui::GetIO().MousePos;
		const float dx = mouse.x - at.x, dy = mouse.y - at.y;
		if (hovered && dx * dx + dy * dy < r * r)
			ImGui::SetTooltip("Cell %d\nRadius %.1f\nGeneration %u", static_cast<int>(i), radius_of(c), c.generation);
	}
}

void SaveLoadTab::draw_details()
{
	if (m_selected_.empty())
	{
		ImGui::TextDisabled("Click a save to see it");
		return;
	}

	ImGui::TextUnformatted(m_selected_.c_str());
	ImGui::SameLine();
	ImGui::BeginDisabled(!m_preview_);
	if (ImGui::SmallButton("Load"))
		Placement::pending = std::make_shared<const OrganismBlueprint>(*m_preview_);
	ImGui::EndDisabled();
	ImGui::SameLine();
	if (ImGui::SmallButton("Delete"))
		m_ask_delete_ = true;

	if (!m_preview_)
	{
		ImGui::TextDisabled("This file can't be read");
		return;
	}
	const OrganismBlueprint& bp = *m_preview_;

	if (!ImGui::BeginTabBar("##details"))
		return;

	if (ImGui::BeginTabItem("Summary"))
	{
		float generation = 0.f, mass = 0.f;
		uint32_t oldest = 0;
		for (const BlueprintCell& c : bp.cells)
		{
			generation += static_cast<float>(c.generation);
			oldest = std::max(oldest, c.generation);
			mass += Body::radius_to_mass(radius_of(c));
		}
		const float n = static_cast<float>(bp.cells.size());

		draw_tile_row({ make_tile("Cells", k_col_a, "%d", static_cast<int>(bp.cells.size())),
			make_tile("Springs", k_col_b, "%d", static_cast<int>(bp.springs.size())),
			make_tile("Generation", k_col_c, "%u", oldest) });
		row_right("Average generation", "%.1f", generation / n);
		row_right("Total mass", "%.1f", mass);
		row_right("Springs per cell", "%.2f", 2.f * static_cast<float>(bp.springs.size()) / n);
		row_right("Saved (UTC)", "%s", m_saved_at_.c_str());
		ImGui::EndTabItem();
	}
	if (ImGui::BeginTabItem("Cell genes"))
	{
		gene_table("cell_genes", bp.cells, &BlueprintCell::genes, k_cell_gene_info);
		ImGui::EndTabItem();
	}
	if (ImGui::BeginTabItem("Spring genes"))
	{
		gene_table("spring_genes", bp.springs, &BlueprintSpring::genes, k_tendon_gene_info);
		ImGui::EndTabItem();
	}
	ImGui::EndTabBar();
}

void SaveLoadTab::draw_delete_popup()
{
	if (m_ask_delete_)
	{
		ImGui::OpenPopup("Delete save?");
		m_ask_delete_ = false;
	}
	if (!ImGui::BeginPopupModal("Delete save?", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
		return;

	ImGui::Text("Delete \"%s\"? This can't be undone.", m_selected_.c_str());
	const bool yes = ImGui::Button("Delete");
	ImGui::SameLine();
	const bool no = ImGui::Button("Cancel");
	if (yes)
	{
		std::error_code ec;
		fs::remove(file_for(m_selected_), ec);
		m_dirty_ = true;
	}
	if (yes || no)
		ImGui::CloseCurrentPopup();
	ImGui::EndPopup();
}