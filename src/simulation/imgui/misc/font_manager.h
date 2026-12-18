#pragma once
#include "appearance.h"
#include <cstdint>
#include <string>
#include <vector>

struct ContextFontState { std::uint32_t generation = 0; };   // one per ImGui context

struct FontEntry
{
	std::string       name;
	std::string       relative;   // empty = built-in font
	float             base_px;    // pixel size at 100%
	std::vector<char> bytes;      // lazily loaded, kept alive for the whole run
};

class FontManager
{
public:
	void scan();
	const std::vector<FontEntry>& entries() const { return m_entries_; }
	int  find_by_name(const std::string& name) const;
	void apply_if_changed(const Appearance& a, ContextFontState& state);   // target ImGui context must be current

private:
	void rebuild(FontEntry& f, float px);
	std::vector<FontEntry> m_entries_;
};