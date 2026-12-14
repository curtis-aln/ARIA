#pragma once

// Pure maths for the microscope HUD. No SFML, no ImGui, so it can be tested with plain g++.

#include <cmath>
#include <cstdio>
#include <string>
#include <string_view>

namespace microscope_scale
{
	struct BarLength
	{
		double microns;
		double pixels;
	};

	// px_per_um = zoom / units_per_um.
	// Picks the largest 1/2/5 x 10^k micron length whose bar is <= max_px wide.
	// Why the fallback: consecutive 1/2/5 steps can be up to 2.5x apart, so a [min_px, max_px] window
	// narrower than that (e.g. 90..220) has tiny zoom ranges where nothing fits. Rather than show no bar
	// there, we return the largest candidate <= max_px even if it is slightly under min_px.
	// Returns microns = 0 only for absurd inputs (non-finite, non-positive, min > max).
	[[nodiscard]] inline BarLength nice_bar(double px_per_um, double min_px, double max_px)
	{
		constexpr BarLength k_none{ 0.0, 0.0 };
		if (!std::isfinite(px_per_um) || !std::isfinite(min_px) || !std::isfinite(max_px))
			return k_none;
		if (px_per_um <= 0.0 || min_px <= 0.0 || max_px < min_px)
			return k_none;

		const double max_len = max_px / px_per_um;
		if (!std::isfinite(max_len) || max_len <= 0.0)
			return k_none;

		constexpr double k_mantissas[3] = { 5.0, 2.0, 1.0 };
		// Tolerance so a bar that is exactly max_px wide is not rejected by rounding noise.
		constexpr double k_eps = 1e-12;

		const int k0 = static_cast<int>(std::floor(std::log10(max_len)));
		for (int k = k0; k >= k0 - 2; --k)
		{
			const double decade = std::pow(10.0, k);
			for (const double m : k_mantissas)
			{
				const double len = m * decade;
				const double px = len * px_per_um;
				if (px <= max_px * (1.0 + k_eps))
					return { len, px };
			}
		}
		return k_none;
	}

	// "500 nm", "20 µm", "1 mm", "2 m". Switch unit at 1 µm, 1000 µm, 1000 mm. Trailing zeros stripped.
	// `micro` is the symbol to use ("µ" or "u").
	[[nodiscard]] inline std::string format_length(double microns, std::string_view micro = "µ")
	{
		std::string unit_um;
		unit_um.reserve(micro.size() + 1);
		unit_um.append(micro).push_back('m');

		double value = 0.0;
		std::string unit;
		if (!std::isfinite(microns) || microns <= 0.0)
		{
			value = 0.0;
			unit = unit_um;
		}
		else if (microns < 1.0)
		{
			value = microns * 1000.0;
			unit = "nm";
		}
		else if (microns < 1000.0)
		{
			value = microns;
			unit = unit_um;
		}
		else if (microns < 1.0e6)
		{
			value = microns / 1000.0;
			unit = "mm";
		}
		else
		{
			value = microns / 1.0e6;
			unit = "m";
		}

		char buf[64];
		std::snprintf(buf, sizeof(buf), "%.3f", value);
		std::string s = buf;
		if (s.find('.') != std::string::npos)
		{
			while (!s.empty() && s.back() == '0')
				s.pop_back();
			if (!s.empty() && s.back() == '.')
				s.pop_back();
		}
		s.push_back(' ');
		s += unit;
		return s;
	}

	// Magnification = how much bigger an object appears on screen than it is.
	// px_per_um = zoom / units_per_um; pixel_pitch_um = physical size of one screen pixel in µm (254 = 100 dpi).
	// Returns 0 for invalid input.
	[[nodiscard]] inline double magnification(double zoom, double units_per_um, double pixel_pitch_um)
	{
		if (!std::isfinite(zoom) || !std::isfinite(units_per_um) || !std::isfinite(pixel_pitch_um))
			return 0.0;
		if (zoom <= 0.0 || units_per_um <= 0.0 || pixel_pitch_um <= 0.0)
			return 0.0;
		return (zoom / units_per_um) * pixel_pitch_um;
	}

	// "x0.0254", "x25.4", "x1,250". Under 1: three significant digits; under 100: one decimal;
	// from 100: whole number with thousands separators.
	[[nodiscard]] inline std::string format_magnification(double mag)
	{
		if (!std::isfinite(mag) || mag <= 0.0)
			return "x0";

		char buf[64];
		if (mag < 1.0)
		{
			std::snprintf(buf, sizeof(buf), "x%.3g", mag);
			return buf;
		}
		// Compare the rounded value so 99.96 becomes "x100" instead of "x100.0".
		if (std::round(mag * 10.0) / 10.0 < 100.0)
		{
			std::snprintf(buf, sizeof(buf), "x%.1f", mag);
			return buf;
		}

		std::snprintf(buf, sizeof(buf), "%.0f", mag);
		const std::string digits = buf;
		std::string out = "x";
		const std::size_t n = digits.size();
		for (std::size_t i = 0; i < n; ++i)
		{
			out.push_back(digits[i]);
			const std::size_t left = n - 1 - i;
			if (left > 0 && left % 3 == 0)
				out.push_back(',');
		}
		return out;
	}
}