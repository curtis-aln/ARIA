#pragma once
#include <string>
#include <vector>

// Text helpers shared by every printer. Non-ASCII glyphs are UTF-8 byte escapes,
// so output does not depend on the source file encoding.
namespace ovec_debug
{
	inline constexpr const char* kEmDash = "\xE2\x80\x94";   // U+2014
	inline constexpr const char* kArrow = "\xE2\x86\x92";    // U+2192
	inline constexpr const char* kTimes = "\xC3\x97";        // U+00D7

	std::string fmt_float(float v, int decimals = 3);
	std::string fmt_signed(int v);       // "+5" / "-5" / "+0"
	std::string fmt_signed(float v);     // "+0.123" / "-0.123"
	std::string ascii_bar(float ratio, int width = 28);   // "[####....] 50%"

	// One block glyph (U+2581..U+2588, or a space) per value, scaled against max_value.
	std::string sparkline(const std::vector<int>& values, int max_value);
}