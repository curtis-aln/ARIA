#include "environment_tab.h"
#include <environment/env_overlay.h>
#include <environment/env_types.h>
#include <imgui.h>
#include <cstdio>

namespace
{
	ImVec4 type_color(const EnvTypeInfo& info, const float alpha = 1.f) { return { info.r / 255.f, info.g / 255.f, info.b / 255.f, alpha }; }

	void draw_inspector(const EnvZone& current, UiContext& ctx)
	{
		EnvZone z = current;
		const EnvTypeInfo& info = env_info(z.type);
		bool changed = false;

		ImGui::TextColored(type_color(info), "%s #%u", info.name, z.id);
		ImGui::SameLine();
		ImGui::TextDisabled("%s", info.tip);
		if (info.stat)
			ImGui::Text("%s: %u", info.stat, z.events);

		ImGui::PushItemWidth(240.f);
		changed |= ImGui::SliderFloat("Radius", &z.radius, 100.f, 20000.f, "%.0f", ImGuiSliderFlags_Logarithmic);
		changed |= ImGui::SliderFloat(info.strength_name, &z.strength, 0.f, info.max_strength, "%.3f");
		changed |= ImGui::SliderFloat("Falloff", &z.falloff, 0.1f, 6.f, "%.2f");
		for (size_t i = 0; i < info.params.size(); ++i)
		{
			const EnvParam& p = info.params[i];
			if (!p.name)
				continue;
			if (p.toggle)
			{
				bool on = z.params[i] > 0.5f;
				if (ImGui::Checkbox(p.name, &on))
				{
					z.params[i] = on ? 1.f : 0.f;
					changed = true;
				}
			}
			else
				changed |= ImGui::SliderFloat(p.name, &z.params[i], p.min, p.max, "%.3f");
		}
		ImGui::PopItemWidth();

		// radiation, plasmids and slick only ever act on cells
		if (z.type != EnvType::Radiation && z.type != EnvType::Plasmid && z.type != EnvType::Slick)
		{
			unsigned flags = z.affects;
			changed |= ImGui::CheckboxFlags("Cells", &flags, AffectCells);
			ImGui::SameLine();
			changed |= ImGui::CheckboxFlags("Food", &flags, AffectFood);
			ImGui::SameLine();
			changed |= ImGui::CheckboxFlags("Matter", &flags, AffectMatter);
			z.affects = static_cast<uint8_t>(flags);
		}

		if (changed)
			env_send(ctx, CommandType::UpdateZone, z);

		if (ImGui::Button("Duplicate"))
		{
			EnvZone copy = current;
			copy.pos += { copy.radius, 0.f };
			copy.events = 0;
			env_send(ctx, CommandType::AddZone, copy);
		}
		ImGui::SameLine();
		if (ImGui::Button("Remove"))
			env_send(ctx, CommandType::RemoveZone, current);
	}
}

void EnvironmentTab::draw(const SimSnapshot& snap, UiContext& ctx)
{
	for (size_t i = 0; i < k_env_types.size(); ++i)
	{
		const EnvTypeInfo& info = k_env_types[i];
		ImGui::PushStyleColor(ImGuiCol_Button, type_color(info, 0.35f));
		if (ImGui::Button(info.name))
			EnvUi::place_type = static_cast<int>(i);
		ImGui::PopStyleColor();
		ImGui::SetItemTooltip("%s", info.tip);
		ImGui::SameLine();
	}
	ImGui::Checkbox("Show", &EnvUi::show);
	ImGui::SameLine();
	if (ImGui::Button("Clear all"))
		env_send(ctx, CommandType::ClearZones);

	if (EnvUi::place_type >= 0)
	{
		ImGui::Text("Click in the world to place");
		ImGui::SameLine();
		if (ImGui::SmallButton("Cancel"))
			EnvUi::place_type = -1;
	}

	ImGui::BeginChild("zone_list", { 220.f, -1.f }, true);
	const EnvZone* selected = nullptr;
	if (snap.env.count == 0)
		ImGui::TextDisabled("No zones yet");
	for (uint32_t i = 0; i < snap.env.count; ++i)
	{
		const EnvZone& z = snap.env.zones[i];
		if (z.id == EnvUi::selected)
			selected = &z;

		ImGui::PushID(static_cast<int>(z.id));
		bool enabled = z.enabled;
		if (ImGui::Checkbox("##on", &enabled))
		{
			EnvZone next = z;
			next.enabled = enabled;
			env_send(ctx, CommandType::UpdateZone, next);
		}
		ImGui::SameLine();
		char name[48];
		std::snprintf(name, sizeof name, "%s #%u", env_info(z.type).name, z.id);
		if (ImGui::Selectable(name, z.id == EnvUi::selected))
			EnvUi::selected = z.id;
		ImGui::PopID();
	}
	ImGui::EndChild();

	ImGui::SameLine();
	ImGui::BeginChild("zone_inspector", { -1.f, -1.f }, false);
	if (selected)
		draw_inspector(*selected, ctx);
	else
		ImGui::TextDisabled("Select a zone, or drag its centre or ring in the world");
	ImGui::EndChild();
}