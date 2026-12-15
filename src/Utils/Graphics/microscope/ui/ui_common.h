#pragma once

#include <imgui.h>

namespace microscope_ui
{
	// Tooltip for the item that was just drawn.
	inline void tip(const char* text)
	{
		if (ImGui::IsItemHovered())
			ImGui::SetTooltip("%s", text);
	}
}