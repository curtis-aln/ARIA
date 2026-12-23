#include "control_panel.h"
#include "../tabs/debug/debug_tab.h"
#include "../tabs/food/food_tab.h"
#include "../tabs/graphs/graphs_tab.h"
#include "../tabs/grid/grid_tab.h"
#include "../tabs/o_vector/o_vector_tab.h"
#include "../tabs/organism/selected_tab.h"
#include "../tabs/sim/simulation_tab.h"
#include "../tabs/graphics/graphics_tab.h"
#include "../tabs/save_load/save_load_tab.h"
#include "../tabs/environment/environment_tab.h"

#include "../misc/ui_scale.h" 
#include "../misc/theme.h"

#include "../misc/widget_alpha.h"

#include <algorithm>
#include <imgui.h>

#include "../misc/imgui_settings.h"
#include <memory>
#include <simulation/context/sim_command.h>
#include <simulation/context/sim_snapshot.h>
#include <utility>

namespace
{
	constexpr float k_popout_min_w = 800.f;
	constexpr float k_popout_min_h = 300.f;
}

ControlPanel::ControlPanel()
{
	m_tabs_.push_back(std::make_unique<SimulationTab>());
	m_tabs_.push_back(std::make_unique<GraphsTab>());
	m_tabs_.push_back(std::make_unique<SelectedTab>());
	m_tabs_.push_back(std::make_unique<EnvironmentTab>());
	m_tabs_.push_back(std::make_unique<GridTab>());
	m_tabs_.push_back(std::make_unique<OVecDebugTab>());
	m_tabs_.push_back(std::make_unique<DebugTab>());
	m_tabs_.push_back(std::make_unique<FoodTab>());
	m_tabs_.push_back(std::make_unique<GraphicsTab>());
	m_tabs_.push_back(std::make_unique<SaveLoadTab>());
}

ControlPanel::~ControlPanel()
{
	close_popout();
}

void ControlPanel::set_main_window(sf::RenderWindow& main)
{
	m_main_ = &main;
}

void ControlPanel::set_popout_init(std::function<void()> fn)
{
	m_popout_init_ = std::move(fn);
}

void ControlPanel::close_popout()
{
	m_popout_.close();
}

void ControlPanel::select_tab(const TabId id)
{
	m_pending_tab_ = static_cast<int>(id);
	m_collapsed_ = false;
	m_visible_ = true;
	if (m_popout_.is_open())
		m_popout_.raise();
}

// ─────────────────────────────────────────────────────────────────────────────
//  Header row
//    docked:      title on the left,  [minimize] [Pop out] [X] on the right
//    popped out:  title on the left,  [Dock] on the right  (the OS title bar handles move / close)
// ─────────────────────────────────────────────────────────────────────────────
void ControlPanel::draw_header()
{
	const ImGuiStyle& style = ImGui::GetStyle();
	const float btn = ImGui::GetFrameHeight();

	const char* mode_label = m_popped_out_ ? "Dock" : "Pop out";
	const float mode_w = ImGui::CalcTextSize(mode_label).x + style.FramePadding.x * 2.f;

	ImGui::PushStyleColor(ImGuiCol_Text, { 0.72f, 0.84f, 1.00f, 1.f });
	ImGui::TextUnformatted(control_panel_window_name);
	ImGui::PopStyleColor();

	if (!m_popped_out_)
	{
		ImGui::SameLine();
		ImGui::SetNextItemWidth(ui::px(70.f));
		ImGui::SliderFloat("##opacity", &m_appearance_.window_alpha, 0.2f, 1.f, "", ImGuiSliderFlags_AlwaysClamp);
		ImGui::SetItemTooltip("%s opacity: %.0f%%", m_popped_out_ ? "Window" : "Panel", m_appearance_.window_alpha * 100.f);

		ImGui::SameLine();
		ImGui::SetNextItemWidth(ui::px(120.f));
		const auto& fonts = m_fonts_.entries();
		const int cur = std::clamp(m_appearance_.font_index, 0, std::max(0, static_cast<int>(fonts.size()) - 1));
		if (ImGui::BeginCombo("##font", fonts.empty() ? "" : fonts[cur].name.c_str()))
		{
			for (int i = 0; i < static_cast<int>(fonts.size()); ++i)
				if (ImGui::Selectable(fonts[i].name.c_str(), i == cur) && i != cur)
				{
					m_appearance_.font_index = i;
					++m_appearance_.generation;
				}
			ImGui::EndCombo();
		}
		ImGui::SetItemTooltip("Font");

		ImGui::SameLine();
		if (ImGui::Button("Aa"))
		{
			m_scale_edit_ = m_appearance_.ui_scale;
			ImGui::OpenPopup("##appearance");
		}
		ImGui::SetItemTooltip("Appearance: UI scale, widget opacity, always on top");
		draw_appearance_popup();
	}

	float total = mode_w;
	if (!m_popped_out_) total += btn + style.ItemSpacing.x + style.ItemSpacing.x + btn;   // [minimize] [mode] [X]

	ImGui::SameLine(ImGui::GetWindowWidth() - style.WindowPadding.x - total);

	if (!m_popped_out_)
	{
		if (ImGui::ArrowButton("##minimize", m_collapsed_ ? ImGuiDir_Down : ImGuiDir_Up))
			m_collapsed_ = !m_collapsed_;
		ImGui::SetItemTooltip("%s", m_collapsed_ ? "Expand" : "Minimize");
		ImGui::SameLine();
	}

	const bool can_toggle = m_popped_out_ || m_main_ != nullptr;
	ImGui::BeginDisabled(!can_toggle);
	if (ImGui::Button(mode_label))
		m_popped_out_ = !m_popped_out_;
	ImGui::EndDisabled();
	ImGui::SetItemTooltip("%s", m_popped_out_ ? "Snap the panel back into the main window"
		: "Move the panel into its own window");

	if (!m_popped_out_)
	{
		ImGui::SameLine();
		if (ImGui::Button("X", { btn, btn }))
			m_visible_ = false;
		ImGui::SetItemTooltip("Hide (F1 to restore)");
	}
}

void ControlPanel::draw_appearance_popup()
{
	if (!ImGui::BeginPopup("##appearance"))
		return;
	Appearance& a = m_appearance_;

	ImGui::TextDisabled("Appearance");

	float pct = m_scale_edit_ * 100.f;
	ImGui::SetNextItemWidth(ui::px(180.f));
	if (ImGui::SliderFloat("##scale", &pct, 50.f, 200.f, "UI scale %.0f%%", ImGuiSliderFlags_AlwaysClamp))
	{
		m_scale_edit_ = pct / 100.f;
		ImGui::GetIO().FontGlobalScale = m_scale_edit_ / a.ui_scale;   // blurry preview while dragging
	}
	if (ImGui::IsItemDeactivatedAfterEdit())
	{
		a.ui_scale = m_scale_edit_;
		++a.generation;                                                // atlas + style rebuilt next frame
	}
	ImGui::SetItemTooltip("The font is rebuilt crisp when you let go.");

	ImGui::Separator();
	ImGui::BeginDisabled(m_popped_out_);   // the OS opacity already fades everything when popped out
	ImGui::Checkbox("Widgets follow panel opacity", &a.link_alpha);
	ImGui::BeginDisabled(a.link_alpha);
	ImGui::SetNextItemWidth(ui::px(180.f));
	ImGui::SliderFloat("##widgets", &a.widget_alpha, 0.15f, 1.f, "Widgets %.2f");
	ImGui::EndDisabled();
	ImGui::EndDisabled();

	ImGui::BeginDisabled(!m_popped_out_);
	ImGui::Checkbox("Pop-out always on top", &a.popout_on_top);
	ImGui::EndDisabled();

	ImGui::EndPopup();
}

// ─────────────────────────────────────────────────────────────────────────────
//  Tabs (identical in both modes)
// ─────────────────────────────────────────────────────────────────────────────
void ControlPanel::draw_tabs(const SimSnapshot& snap, UiContext& ctx)
{
	// Child panels are drawn on top of the window background, so their own alpha has to follow the opacity slider too.
	// (The pop-out window has no slider, so it keeps the theme's value.)
		// Declared first so it is destroyed last: the style stack stays LIFO. Skipped when popped out (OS opacity, Phase 5).
	const WidgetAlphaScope widgets(m_popped_out_ ? 1.f : m_appearance_.effective_widget_alpha());

	ImVec4 child_bg = ImGui::GetStyleColorVec4(ImGuiCol_ChildBg);
	if (!m_popped_out_)
		child_bg.w *= m_appearance_.window_alpha;

	ImGui::PushStyleColor(ImGuiCol_ChildBg, child_bg);

	ImGui::Spacing();

	if (ImGui::BeginTabBar("##tabs", ImGuiTabBarFlags_DrawSelectedOverline))
	{
		for (int i = 0; i < static_cast<int>(m_tabs_.size()); ++i)
		{
			auto& tab = m_tabs_[i];
			const ImGuiTabItemFlags tab_flags = (i == m_pending_tab_) ? ImGuiTabItemFlags_SetSelected : 0;

			if (ImGui::BeginTabItem(tab->label(), nullptr, tab_flags))
			{
				ImGui::Spacing();
				tab->draw(snap, ctx);
				ImGui::Spacing();
				ImGui::EndTabItem();
			}
		}
		ImGui::EndTabBar();
	}

	m_pending_tab_ = -1;
	ImGui::PopStyleColor();
}

// ─────────────────────────────────────────────────────────────────────────────
//  Docked — the original in-window panel
// ─────────────────────────────────────────────────────────────────────────────
void ControlPanel::draw_docked(const SimSnapshot& snap, UiContext& ctx)
{
	const ImVec2 disp = ImGui::GetIO().DisplaySize;
	const float PANEL_W = (4.f / 5.f) * disp.x;
	const float PANEL_H = (7.f / 20.f) * disp.y;

	ImGui::SetNextWindowPos({ 10.f, 10.f }, ImGuiCond_Always);
	ImGui::SetNextWindowSize({ PANEL_W, m_collapsed_ ? 0.f : PANEL_H }, ImGuiCond_Always);
	ImGui::SetNextWindowBgAlpha(m_appearance_.window_alpha);

	constexpr ImGuiWindowFlags flags =
		ImGuiWindowFlags_NoResize |          // user can't drag the window edges to resize it
		//ImGuiWindowFlags_NoMove |            // user can't drag the window around
		ImGuiWindowFlags_NoScrollbar |       // window itself never shows a scrollbar (child panels still can)
		//ImGuiWindowFlags_NoScrollWithMouse |  // (disabled) would stop the mouse wheel scrolling the window
		ImGuiWindowFlags_NoTitleBar |        // hides the title bar (you draw your own title text instead)
		ImGuiWindowFlags_NoSavedSettings;    // don't save/restore position and size in imgui.ini

	ImGui::Begin("##ARIACtrl", nullptr, flags);

	const bool was_popped_out = m_popped_out_;
	draw_header();

	// If "Pop out" was just clicked, skip the body: the panel moves to its own window next frame.
	if (m_popped_out_ == was_popped_out && !m_collapsed_)
	{
		draw_tabs(snap, ctx);
	}

	ImGui::End();
}

// ─────────────────────────────────────────────────────────────────────────────
//  Popped out — the panel lives in a second OS window with its own ImGui context
// ─────────────────────────────────────────────────────────────────────────────
void ControlPanel::draw_popped_out(const SimSnapshot& snap, UiContext& ctx)
{
	if (!m_popout_.is_open())
	{
		const ImVec2 disp = ImGui::GetIO().DisplaySize;
		const auto w = static_cast<unsigned>(std::max(ui::px(k_popout_min_w), (4.f / 5.f) * disp.x));
		const auto h = static_cast<unsigned>(std::max(ui::px(k_popout_min_h), (7.f / 20.f) * disp.y));

		const auto init_popout = [this]
			{
				m_popout_font_state_ = {};
				m_popout_alpha_applied_ = -1.f;
				m_popout_top_applied_ = -1;
				m_fonts_.apply_if_changed(m_appearance_, m_popout_font_state_);   // pop-out context is current here
				apply_aria_implot_theme();                                        // its ImPlot context was unthemed
			};

		if (!m_main_ || !m_popout_.open(*m_main_, w, h, control_panel_window_name, init_popout))
		{
			m_popped_out_ = false;           // couldn't open: stay docked
			return;
		}
	}

	if (m_popout_alpha_applied_ != m_appearance_.window_alpha)
	{
		m_popout_.set_opacity(m_appearance_.window_alpha);
		m_popout_alpha_applied_ = m_appearance_.window_alpha;
	}
	if (m_popout_top_applied_ != static_cast<int>(m_appearance_.popout_on_top))
	{
		m_popout_.set_always_on_top(m_appearance_.popout_on_top);
		m_popout_top_applied_ = static_cast<int>(m_appearance_.popout_on_top);
	}

	m_popout_.set_visible(true);

	// Placeholder left in the main window so there's always a way back.
	{
		constexpr ImGuiWindowFlags chip_flags =
			ImGuiWindowFlags_NoDecoration |
			ImGuiWindowFlags_AlwaysAutoResize |
			ImGuiWindowFlags_NoMove |
			ImGuiWindowFlags_NoSavedSettings;

		ImGui::SetNextWindowPos({ 10.f, 10.f }, ImGuiCond_Always);
		ImGui::SetNextWindowBgAlpha(0.80f);
		ImGui::Begin("##ARIAPopped", nullptr, chip_flags);
		ImGui::TextDisabled("Control panel is in its own window");
		ImGui::SameLine();
		if (ImGui::Button("Dock"))
			m_popped_out_ = false;
		ImGui::End();
	}

	const bool alive = m_popout_.frame([&](ImVec2 size)
		{
			constexpr ImGuiWindowFlags flags =
				ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
				ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoSavedSettings |
				ImGuiWindowFlags_NoBringToFrontOnFocus;

			ImGui::SetNextWindowPos({ 0.f, 0.f }, ImGuiCond_Always);
			ImGui::SetNextWindowSize(size, ImGuiCond_Always);

			ImGui::SetNextWindowBgAlpha(1.f);
			if (ImGui::Begin("##ARIACtrlPop", nullptr, flags))
			{
				draw_header();
				draw_tabs(snap, ctx);
			}
			ImGui::End();
		}, [this] { m_fonts_.apply_if_changed(m_appearance_, m_popout_font_state_); });

	if (!alive)
		m_popped_out_ = false;               // OS window closed by the user == dock
}

// ─────────────────────────────────────────────────────────────────────────────
//  Draw
// ─────────────────────────────────────────────────────────────────────────────
void ControlPanel::draw(const SimSnapshot& snap, UiContext& ctx, float dt)
{
	if (ImGui::IsKeyPressed(ImGuiKey_F1, false))
		m_visible_ = !m_visible_;

	// Docking (button, chip, or closing the OS window) tears the pop-out down.
	if (!m_popped_out_ && m_popout_.is_open())
		m_popout_.close();

	if (!m_visible_)
	{
		m_popout_.set_visible(false);

		constexpr ImGuiWindowFlags mini_flags =
			ImGuiWindowFlags_NoDecoration |
			ImGuiWindowFlags_AlwaysAutoResize |
			ImGuiWindowFlags_NoMove |
			ImGuiWindowFlags_NoSavedSettings;

		ImGui::SetNextWindowPos({ 10.f, 10.f }, ImGuiCond_Always);
		ImGui::SetNextWindowBgAlpha(0.80f);
		ImGui::Begin("##ARIAShow", nullptr, mini_flags);
		if (ImGui::Button("Show panel (F1)"))
			m_visible_ = true;
		ImGui::End();
		return;
	}

	if (m_popped_out_)
		draw_popped_out(snap, ctx);
	else
		draw_docked(snap, ctx);

	warnings.draw();
}

void ControlPanel::init_appearance()
{
	m_fonts_.scan();
	apply_appearance();
}

void ControlPanel::apply_appearance()
{
	m_fonts_.apply_if_changed(m_appearance_, m_main_font_state_);
}