#include "../cell_manager.h"


void CellManager::add_cells_to_render_data(RenderData& rend_data, const sf::FloatRect& visible_bounds, const bool show_only_newborns)
{
	const size_t first = rend_data.positions.size();

	for (const Cell* cell : all_cells_)
	{
		Body* body = bodies_->at(cell->body_id_);
		const sf::Vector2f pos = body->get_pos();
		const sf::Vector2f vel = body->get_vel();

		if (!visible_bounds.contains(pos))
			continue;

		if (show_only_newborns && cell->should_try_connect_to_others())
			continue;

		rend_data.outer_colors.push_back(cell->outer_color());
		rend_data.inner_colors.push_back(cell->inner_color());
		rend_data.positions.push_back(pos);
		rend_data.velocities.push_back(vel);
		rend_data.radii.push_back(body->get_radius());
		rend_data.ages.push_back(cell->internal_clock_);
		rend_data.ids.push_back(cell->id_);
	}

	rend_data.cell_range = rend_data.range_since(first);
}

void CellManager::add_tendons_to_render_data(RenderData& rend_data, const sf::FloatRect& visible_bounds, const bool show_only_newborns)
{
	for (Tendon* tendon : all_tendons_)
	{
		Cell* cell_a = all_cells_.at(tendon->cell_A_id);
		Body* body_a = bodies_->at(cell_a->body_id_);

		const sf::Vector2f pos_a = body_a->get_pos();
		const sf::Vector2f vel_a = body_a->get_vel();
		bool cell_a_visible = visible_bounds.contains(pos_a);
		bool cell_a_newborn = cell_a->internal_clock_ < CellSettings::infant_time;

		if (show_only_newborns && cell_a_newborn)
			continue;

		Cell* cell_b = all_cells_.at(tendon->cell_B_id);
		Body* body_b = bodies_->at(cell_b->body_id_);

		const sf::Vector2f pos_b = body_b->get_pos();
		const sf::Vector2f vel_b = body_b->get_vel();
		bool cell_b_visible = visible_bounds.contains(pos_b);
		bool cell_b_newborn = cell_b->internal_clock_ < CellSettings::infant_time;

		if (show_only_newborns && cell_b_newborn)
			continue;

		if (!cell_a_visible && !cell_b_visible)
			continue;

		const float min_dist = body_a->get_radius() + body_b->get_radius();

		// The reason why we cant use indexing to fill this array is because we dont know how many bodies are not active,
		// so it messes with the indexing and leads to null connections
		rend_data.tendon_connections.push_back({
			pos_a,
			pos_b,
			tendon->genome.outer_color(),
			min_dist,
			min_dist * 3.f,
			tendon->stress });
	}
}

void CellManager::add_matter_to_render_data(RenderData& rend_data, const sf::FloatRect& visible_bounds)
{
	const size_t first = rend_data.positions.size();

	for (const CellMatter* matter : all_cell_matter_)
	{
		Body* body = bodies_->at(matter->body_id_);
		const sf::Vector2f pos = body->get_pos();
		const sf::Vector2f vel = body->get_vel();

		if (!visible_bounds.contains(pos))
			continue;

		rend_data.outer_colors.push_back(matter->outer_color());
		rend_data.inner_colors.push_back(matter->inner_color());
		rend_data.positions.push_back(pos);
		rend_data.velocities.push_back(vel);
		rend_data.radii.push_back(body->get_radius());
		rend_data.ages.push_back(matter->time_alive);
		rend_data.ids.push_back(matter->id_);
	}
	rend_data.matter_range = rend_data.range_since(first);
}


void CellManager::fill_snapshot(SimSnapshot& snapshot, sf::FloatRect& visible_bounds) const
{
	snapshot.protozoa_tracker = protozoa_tracker_;

	snapshot.world_stats.highlighted_cells = selected_cells_indexes_.count;
}
