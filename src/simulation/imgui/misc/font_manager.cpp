#include "font_manager.h"
#include "../../../Utils/Graphics/font_renderer.hpp"   // adjust to its real path
#include <algorithm>
#include <imgui.h>
#include <imgui-SFML.h>

namespace
{
	const ImWchar* glyph_ranges()   // static: must outlive the atlas build
	{
		static const ImWchar ranges[] = {
			0x0020, 0x00FF,   // Basic Latin + Latin-1
			0x0100, 0x017F,   // Latin Extended-A
			0x0370, 0x03FF,   // Greek
			0x2190, 0x21FF,   // arrows
			0x2200, 0x22FF,   // math operators
			0 };
		return ranges;
	}
}

void FontManager::scan()
{
	m_entries_.clear();
	m_entries_.push_back({ "Default (built-in)",{}, 13.f,{} });
	for (FontFile& f : list_media_fonts())
	{
		const float px = f.name.find("Mono") != std::string::npos ? 14.f : 15.f;
		m_entries_.push_back({ std::move(f.name), std::move(f.relative), px,{} });
	}
}

int FontManager::find_by_name(const std::string& name) const
{
	for (int i = 0; i < static_cast<int>(m_entries_.size()); ++i)
		if (m_entries_[i].name == name) return i;
	return 0;
}

void FontManager::apply_if_changed(const Appearance& a, ContextFontState& state)
{
	if (m_entries_.empty() || state.generation == a.generation)
		return;
	FontEntry& f = m_entries_[std::clamp(a.font_index, 0, static_cast<int>(m_entries_.size()) - 1)];
	rebuild(f, f.base_px * a.ui_scale);
	ui::set_scale(a.ui_scale);
	apply_style_scale(a.ui_scale);
	state.generation = a.generation;
}

void FontManager::rebuild(FontEntry& f, const float px)
{
	ImGuiIO& io = ImGui::GetIO();
	io.Fonts->Clear();
	io.FontDefault = nullptr;   // Clear() frees the fonts; don't keep a dangling pointer

	ImFont* font = nullptr;
	if (!f.relative.empty())
	{
		if (f.bytes.empty())
			f.bytes = read_font_bytes(f.relative);
		if (!f.bytes.empty())
		{
			ImFontConfig cfg;
			cfg.OversampleH = 2; cfg.OversampleV = 1; cfg.PixelSnapH = true;
			cfg.FontDataOwnedByAtlas = false;   // we own the bytes
			font = io.Fonts->AddFontFromMemoryTTF(f.bytes.data(), static_cast<int>(f.bytes.size()), px, &cfg, glyph_ranges());
		}
	}
	if (!font)   // built-in, or missing/unreadable file
	{
		ImFontConfig cfg;
		cfg.SizePixels = px;
		io.Fonts->AddFontDefault(&cfg);
	}

	io.FontGlobalScale = 1.f;   // atlas is already at the final pixel size
	ImGui::SFML::UpdateFontTexture();
	// FontGlobalScale is deliberately untouched until Phase 4
}