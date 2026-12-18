#pragma once

#include <SFML/Graphics.hpp>
#include <filesystem>
#include <iostream>
#include <string>
#include <algorithm>
#include <cctype>
#include <fstream>
#include <vector>

#include "ui_scale.h"
#include "theme.h"

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

// Directory containing the running executable. Computed once.
inline const std::filesystem::path& exe_dir()
{
	static const std::filesystem::path dir = []() -> std::filesystem::path
		{
#ifdef _WIN32
			std::wstring buf(MAX_PATH, L'\0');
			for (;;)   // grow until the path fits (long paths overflow MAX_PATH)
			{
				const DWORD n = GetModuleFileNameW(nullptr, buf.data(), static_cast<DWORD>(buf.size()));
				if (n == 0) return std::filesystem::current_path();
				if (n < buf.size()) { buf.resize(n); break; }
				buf.resize(buf.size() * 2);
			}
			return std::filesystem::path(buf).parent_path();
#else
			std::error_code ec;
			const auto p = std::filesystem::canonical("/proc/self/exe", ec);
			return ec ? std::filesystem::current_path() : p.parent_path();   // macOS etc: cwd
#endif
		}();
	return dir;
}

inline std::filesystem::path resolve_media_file(const std::string& relative)
{
	std::error_code ec;
	const auto candidate = exe_dir() / relative;
	return std::filesystem::exists(candidate, ec) ? candidate : std::filesystem::path(relative);
}

inline std::string resolve_media_path(const std::string& relative)
{
	return resolve_media_file(relative).string();
}

struct FontFile
{
	std::string name;       // "Roboto Bold"
	std::string relative;   // "media/fonts/Roboto-Bold.ttf"
};

inline std::vector<FontFile> list_media_fonts(const std::string& dir = "media/fonts")
{
	std::vector<FontFile> out;
	std::error_code ec;
	for (std::filesystem::directory_iterator it(exe_dir() / dir, ec), end; !ec && it != end; it.increment(ec))
	{
		if (!it->is_regular_file(ec)) continue;
		std::string ext = it->path().extension().string();
		std::transform(ext.begin(), ext.end(), ext.begin(),
			[](const unsigned char c) { return static_cast<char>(std::tolower(c)); });
		if (ext != ".ttf" && ext != ".otf") continue;

		std::string name = it->path().stem().string();
		std::replace_if(name.begin(), name.end(), [](const char c) { return c == '-' || c == '_'; }, ' ');
		out.push_back({ std::move(name), dir + "/" + it->path().filename().string() });
	}
	std::sort(out.begin(), out.end(), [](const FontFile& a, const FontFile& b) { return a.name < b.name; });
	return out;
}

inline std::vector<char> read_font_bytes(const std::string& relative)
{
	std::ifstream f(resolve_media_file(relative), std::ios::binary | std::ios::ate);
	if (!f) return {};
	std::vector<char> data(static_cast<std::size_t>(f.tellg()));
	f.seekg(0);
	f.read(data.data(), static_cast<std::streamsize>(data.size()));
	return f ? data : std::vector<char>{};
}

struct TextPacket
{
	sf::Vector2f position{};
	std::string  text{};
	float        rotation{};
	bool         centered{};
};

// One font + one reusable sf::Text. Not copyable/movable: m_text_ points at m_font_.
class Font
{
	sf::Font          m_font_;
	sf::Text          m_text_;
	sf::RenderWindow* m_window_;
	std::string       font_location_;
	std::string       last_string_;   // what m_text_ currently holds
	bool              loaded_ = false;

	// Skips the UTF-8 -> sf::String conversion (heap allocation) when the text hasn't changed.
	void set_string(const std::string& s)
	{
		if (s == last_string_) return;
		m_text_.setString(sf::String::fromUtf8(s.begin(), s.end()));
		last_string_ = s;
	}

public:
	Font(const Font&) = delete;
	Font& operator=(const Font&) = delete;

	explicit Font(sf::RenderWindow* window = nullptr, const unsigned font_size = 16,
		const std::string& font_location = "media/fonts/Roboto-Bold.ttf")
		: m_text_(m_font_), m_window_(window)
	{
		set_font_size(font_size);
		if (!font_location.empty())
			set_font(font_location);
	}

	bool set_font(const std::string& location)
	{
		font_location_ = location;
		const std::string resolved = resolve_media_path(location);

		loaded_ = m_font_.openFromFile(resolved);
		if (!loaded_)
			std::cerr << "[ERROR]: Failed to load font from: " << resolved << '\n';

		// Reloading in place keeps m_font_'s address, so sf::Text::setFont would be a no-op and the
		// old glyph geometry would stay cached. Changing the string forces a rebuild.
		m_text_.setString("");
		last_string_.clear();
		return loaded_;
	}

	void set_font_size(const unsigned font_size)
	{
		if (font_size > 0)   // size 0 is invisible
			m_text_.setCharacterSize(font_size);
	}

	void set_fill_color(const sf::Color color = sf::Color::White) { m_text_.setFillColor(color); }
	void set_render_window(sf::RenderWindow* window) { m_window_ = window; }

	const std::string& get_font_location() const { return font_location_; }
	bool is_loaded() const { return loaded_; }

	// `rotation` (degrees) pivots around the text centre if `centered`, otherwise around the top-left.
	void draw(const sf::Vector2f& position, const std::string& string_text, const bool centered = false,
		const float rotation = 0.f, sf::RenderWindow* render_window = nullptr)
	{
		sf::RenderWindow* target = render_window ? render_window : m_window_;
		if (!loaded_ || !target || string_text.empty())
			return;

		set_string(string_text);

		if (centered)
		{
			const sf::FloatRect b = m_text_.getLocalBounds();
			m_text_.setOrigin(b.position + b.size / 2.f);
		}
		else
			m_text_.setOrigin({ 0.f, 0.f });

		m_text_.setRotation(sf::degrees(rotation));
		m_text_.setPosition(position);
		target->draw(m_text_);
	}

	void draw(const TextPacket& p) { draw(p.position, p.text, p.centered, p.rotation); }

	sf::Vector2f get_text_size(const std::string& string_text)
	{
		if (!loaded_) return {};
		set_string(string_text);
		return m_text_.getLocalBounds().size;
	}
};