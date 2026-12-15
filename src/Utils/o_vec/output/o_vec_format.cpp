#include "o_vec_format.h"
#include <algorithm>
#include <iomanip>
#include <sstream>

namespace ovec_debug
{
	std::string fmt_float(float v, int decimals)
	{
		std::ostringstream oss;
		oss << std::fixed << std::setprecision(decimals) << v;
		return oss.str();
	}

	std::string fmt_signed(int v)
	{
		return (v >= 0 ? "+" : "") + std::to_string(v);
	}

	std::string fmt_signed(float v)
	{
		return (v >= 0 ? "+" : "") + fmt_float(v);
	}

	std::string ascii_bar(float ratio, int width)
	{
		ratio = std::max(0.0f, std::min(1.0f, ratio));
		const int filled = static_cast<int>(ratio * width);
		std::string bar(1, '[');
		bar.append(filled, '#');
		bar.append(width - filled, '.');
		bar += "] ";
		bar += std::to_string(static_cast<int>(ratio * 100.0f)) + "%";
		return bar;
	}

	std::string sparkline(const std::vector<int>& values, int max_value)
	{
		static const char* const glyphs[] = {
			" ", "\xE2\x96\x81", "\xE2\x96\x82", "\xE2\x96\x83", "\xE2\x96\x84",
			"\xE2\x96\x85", "\xE2\x96\x86", "\xE2\x96\x87", "\xE2\x96\x88" };
		std::string out;
		for (const int v : values)
		{
			const int tier = (max_value > 0) ? (v * 8 / max_value) : 0;
			out += glyphs[std::max(0, std::min(8, tier))];
		}
		return out;
	}
}