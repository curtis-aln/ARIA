#include "food_view.h"
#include "body_section.h"
#include <implot.h>

using namespace org_ui;

namespace
{
	constexpr float k_overview_w = 240.f;
	constexpr size_t k_max_samples = 4000;
	constexpr ImVec4 k_col_age = { 0.45f, 0.75f, 1.00f, 1.f };
	constexpr ImVec4 k_col_food = { 0.95f, 0.75f, 0.25f, 1.f };

	float repro_threshold() { return Food::final_nutrients * Food::nutrient_reproductive_threshold; }

	Status food_status(const Food& f)
	{
		if (f.age >= Food::death_age)                        return { "DYING", k_en_state_starving };
		if (f.age < f.fully_grown_age)                       return { "GROWING", k_col_age };
		if (f.time_since_last_reproduced < Food::repro_cooldown) return { "COOLING DOWN", k_en_state_ok };
		if (f.nutrients < repro_threshold())                 return { "LOW NUTRIENTS", k_en_col_warn };
		return { "READY", k_en_state_ready };
	}

	void check(const char* label, const bool ok)
	{
		row_right(label, ok ? k_en_col_good : k_en_col_bad, "%s", ok ? "yes" : "no");
	}

	void draw_overview(const Food& f, const Body& body, const int id)
	{
		char title[32];
		std::snprintf(title, sizeof title, "Food #%d", id);
		draw_status_header(title, food_status(f));

		draw_tile_row({ make_tile("Age", k_col_age, "%d", static_cast<int>(f.age)),
			make_tile("Nutrients", k_col_food, "%.1f", f.nutrients) });
		draw_tile_row({ make_tile("Mass", k_en_col_cell_band, "%.1f", body.get_mass()),
			make_tile("Radius", k_en_col_cell_band, "%.1f", body.get_radius()) });
		ImGui::Spacing();
		stat_bar("Nutrients", f.nutrients, Food::final_nutrients, k_col_food, 0.f, "%.1f / %.1f");
	}

	void draw_lifecycle(const Food& f)
	{
		section("Maturity");
		stat_bar("Grown", f.age, f.fully_grown_age, k_col_age);
		stat_bar("Lifespan", f.age, Food::death_age, k_en_col_integrity);

		if (f.age >= Food::death_age)
		{
			const float range = Food::final_nutrients - Food::initial_nutrients;
			const float drain = range > 0.f ? (f.nutrients - Food::initial_nutrients) * f.fully_grown_age / range : 0.f;
			row_right("Removal in (ticks)", "%.0f", std::max({ 0.f, drain, Food::spawn_immunity - f.age }));
		}
		else
			row_right("Dying in (ticks)", "%.0f", Food::death_age - f.age);

		section("Reproduction");
		check("Fully grown", f.age >= f.fully_grown_age);
		check("Enough nutrients", f.nutrients >= repro_threshold());
		check("Cooldown over", f.time_since_last_reproduced >= Food::repro_cooldown);
		check("Not dying", f.age < Food::death_age);
		row_right("Threshold", "%.1f", repro_threshold());
		row_right("Since last offspring", "%d / %d", static_cast<int>(f.time_since_last_reproduced),
			static_cast<int>(Food::repro_cooldown));
		row_right("Spawn immunity", "%.0f", Food::spawn_immunity);
	}

	void swatch(const char* label, const sf::Color c)
	{
		ImGui::ColorButton(label, { c.r / 255.f, c.g / 255.f, c.b / 255.f, c.a / 255.f },
			ImGuiColorEditFlags_AlphaPreviewHalf);
		ImGui::SameLine();
		ImGui::Text("%s  %d, %d, %d  a %d", label, c.r, c.g, c.b, c.a);
	}
}

void FoodView::record(const Food& food, const int id)
{
	const float age = food.age;
	if (id != m_history_id_ || (!m_ages_.empty() && age < m_ages_.back()))
	{
		m_history_id_ = id;
		m_ages_.clear();
		m_nutrients_.clear();
	}
	if (!m_ages_.empty() && age == m_ages_.back())
		return;
	if (m_ages_.size() >= k_max_samples)
	{
		m_ages_.erase(m_ages_.begin());
		m_nutrients_.erase(m_nutrients_.begin());
	}
	m_ages_.push_back(age);
	m_nutrients_.push_back(food.nutrients);
}

void FoodView::draw(const SimSnapshot& snap)
{
	const Food& food = snap.food_tracker.food;
	const Body& body = snap.food_tracker.body;
	const int id = snap.food_tracker.selected_id;
	record(food, id);

	ImGui::BeginChild("food_overview", { k_overview_w, -1.f }, false);
	draw_overview(food, body, id);
	ImGui::EndChild();

	ImGui::SameLine();
	ImGui::BeginChild("food_tabs", { -1.f, -1.f }, false);
	if (ImGui::BeginTabBar("##food_tabs"))
	{
		if (ImGui::BeginTabItem("Lifecycle")) { draw_lifecycle(food);    ImGui::EndTabItem(); }
		if (ImGui::BeginTabItem("Body")) { draw_body_section(body);      ImGui::EndTabItem(); }
		if (ImGui::BeginTabItem("Appearance"))
		{
			swatch("Inner", food.color_inner);
			swatch("Outer", food.color_outer);
			row("Vibration", "%.3f, %.3f", food.vibration_x, food.vibration_y);
			ImGui::EndTabItem();
		}
		if (ImGui::BeginTabItem("History"))
		{
			if (ImPlot::BeginPlot("Nutrients by age", { -1.f, -1.f }))
			{
				ImPlot::SetupAxes("age", "nutrients", ImPlotAxisFlags_AutoFit, ImPlotAxisFlags_AutoFit);
				ImPlot::PlotLine("nutrients", m_ages_.data(), m_nutrients_.data(), static_cast<int>(m_ages_.size()));
				ImPlot::EndPlot();
			}
			ImGui::EndTabItem();
		}
		ImGui::EndTabBar();
	}
	ImGui::EndChild();
}