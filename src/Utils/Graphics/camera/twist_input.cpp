#include "twist_input.h"

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#define WIN32_LEAN_AND_MEAN
#include <Windows.h>
#include <hidsdi.h>
#pragma comment(lib, "hid.lib")

#include <algorithm>
#include <cmath>
#include <iostream>
#include <vector>

namespace
{
	constexpr USAGE k_page_generic = 0x01, k_page_digitizer = 0x0D;
	constexpr USAGE k_touchpad = 0x05, k_x = 0x30, k_y = 0x31;
	constexpr USAGE k_tip = 0x42, k_contact_id = 0x51, k_contact_count = 0x54;

	constexpr float k_start_deg = 20.f;   // twist needed before rotation starts, so pinches don't rotate
	constexpr float k_rad_to_deg = 57.2957795f;

	struct Contact { ULONG id; float x, y; };

	std::vector<Contact> g_frame;    // fingers collected for the current frame
	ULONG g_expected = 0, g_seen = 0;

	ULONG g_id_a = 0, g_id_b = 0;
	bool  g_tracking = false, g_engaged = false;
	float g_prev_angle = 0.f, g_accum = 0.f, g_output = 0.f;

	void finish_frame()
	{
		if (g_frame.size() != 2)
		{
			g_tracking = false;
			return;
		}
		if (g_frame[0].id > g_frame[1].id)
			std::swap(g_frame[0], g_frame[1]);

		const Contact& a = g_frame[0];
		const Contact& b = g_frame[1];
		const float angle = std::atan2(b.y - a.y, b.x - a.x) * k_rad_to_deg;

		if (!g_tracking || a.id != g_id_a || b.id != g_id_b)
		{
			g_tracking = true;
			g_engaged = false;
			g_accum = 0.f;
			g_id_a = a.id;
			g_id_b = b.id;
		}
		else
		{
			const float delta = std::remainder(angle - g_prev_angle, 360.f);
			if (g_engaged)
				g_output += delta;
			else
			{
				g_accum += delta;
				g_engaged = std::abs(g_accum) > k_start_deg;   // the first few degrees are not applied, so no jump
			}
		}
		g_prev_angle = angle;
	}

	// Scales a raw axis value to physical units, so that angles are not stretched
	bool read_axis(const std::vector<HIDP_VALUE_CAPS>& caps, const USHORT link, const USAGE usage,
		const PHIDP_PREPARSED_DATA data, PCHAR report, const ULONG size, float& out)
	{
		for (const HIDP_VALUE_CAPS& c : caps)
		{
			if (c.LinkCollection != link || c.UsagePage != k_page_generic || c.IsRange || c.NotRange.Usage != usage)
				continue;

			ULONG value = 0;
			if (HidP_GetUsageValue(HidP_Input, k_page_generic, link, usage, &value, data, report, size) != HIDP_STATUS_SUCCESS)
				return false;

			const float logical = static_cast<float>(c.LogicalMax - c.LogicalMin);
			const float physical = static_cast<float>(c.PhysicalMax - c.PhysicalMin);
			const float scale = logical > 0.f && physical > 0.f ? physical / logical : 1.f;
			out = static_cast<float>(value) * scale;
			return true;
		}
		return false;
	}

	void parse_report(const std::vector<HIDP_VALUE_CAPS>& caps, const PHIDP_PREPARSED_DATA data, PCHAR report, const ULONG size)
	{
		// The first report of a frame carries the finger count; any follow-up reports carry 0
		ULONG count = 0;
		if (HidP_GetUsageValue(HidP_Input, k_page_digitizer, 0, k_contact_count, &count, data, report, size) != HIDP_STATUS_SUCCESS)
			return;
		if (count > 0)
		{
			g_frame.clear();
			g_expected = count;
			g_seen = 0;
		}
		if (g_seen >= g_expected)
			return;

		// Each X capability marks one finger slot in this report
		for (const HIDP_VALUE_CAPS& c : caps)
		{
			if (g_seen >= g_expected)
				break;
			if (c.UsagePage != k_page_generic || c.IsRange || c.NotRange.Usage != k_x)
				continue;

			const USHORT link = c.LinkCollection;
			++g_seen;

			USAGE usages[16]{};
			ULONG n = 16;
			if (HidP_GetUsages(HidP_Input, k_page_digitizer, link, usages, &n, data, report, size) != HIDP_STATUS_SUCCESS
				|| std::find(usages, usages + n, k_tip) == usages + n)
				continue;   // this finger has lifted

			Contact contact{};
			if (HidP_GetUsageValue(HidP_Input, k_page_digitizer, link, k_contact_id, &contact.id, data, report, size) == HIDP_STATUS_SUCCESS
				&& read_axis(caps, link, k_x, data, report, size, contact.x)
				&& read_axis(caps, link, k_y, data, report, size, contact.y))
				g_frame.push_back(contact);
		}

		if (g_seen >= g_expected)
			finish_frame();
	}
}

void register_twist_input(const sf::WindowHandle window)
{
	const RAWINPUTDEVICE device{ k_page_digitizer, k_touchpad, 0, window };
	if (!RegisterRawInputDevices(&device, 1, sizeof(device)))
		std::cout << "[INFO]: touchpad raw input unavailable, twist to rotate is disabled\n";
	g_tracking = false;
}

void handle_twist_input(const long long lparam)
{
	const auto handle = reinterpret_cast<HRAWINPUT>(static_cast<LPARAM>(lparam));

	UINT bytes = 0;
	if (GetRawInputData(handle, RID_INPUT, nullptr, &bytes, sizeof(RAWINPUTHEADER)) != 0 || bytes == 0)
		return;
	std::vector<BYTE> buffer(bytes);
	if (GetRawInputData(handle, RID_INPUT, buffer.data(), &bytes, sizeof(RAWINPUTHEADER)) != bytes)
		return;
	auto* raw = reinterpret_cast<RAWINPUT*>(buffer.data());
	if (raw->header.dwType != RIM_TYPEHID)
		return;

	UINT data_bytes = 0;
	if (GetRawInputDeviceInfoW(raw->header.hDevice, RIDI_PREPARSEDDATA, nullptr, &data_bytes) != 0 || data_bytes == 0)
		return;
	std::vector<BYTE> preparsed(data_bytes);
	if (GetRawInputDeviceInfoW(raw->header.hDevice, RIDI_PREPARSEDDATA, preparsed.data(), &data_bytes) == static_cast<UINT>(-1))
		return;
	const auto data = reinterpret_cast<PHIDP_PREPARSED_DATA>(preparsed.data());

	HIDP_CAPS device_caps{};
	if (HidP_GetCaps(data, &device_caps) != HIDP_STATUS_SUCCESS || device_caps.NumberInputValueCaps == 0)
		return;
	USHORT count = device_caps.NumberInputValueCaps;
	std::vector<HIDP_VALUE_CAPS> caps(count);
	if (HidP_GetValueCaps(HidP_Input, caps.data(), &count, data) != HIDP_STATUS_SUCCESS)
		return;
	caps.resize(count);

	for (DWORD i = 0; i < raw->data.hid.dwCount; ++i)
		parse_report(caps, data, reinterpret_cast<PCHAR>(raw->data.hid.bRawData + i * raw->data.hid.dwSizeHid),
			raw->data.hid.dwSizeHid);
}

float take_twist_degrees()
{
	const float out = g_output;
	g_output = 0.f;
	return out;
}

#else

void register_twist_input(sf::WindowHandle) {}
void handle_twist_input(long long) {}
float take_twist_degrees() { return 0.f; }

#endif