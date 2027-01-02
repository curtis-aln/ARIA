#include "../world.h"

namespace
{
	template <typename T>
	bool is_live(const o_vector<T>& items, const int id)
	{
		return id >= 0 && id < static_cast<int>(items.active_.size()) && items.active_[id];
	}

	// Closest item under the point, or nullptr.
	template <typename T>
	const T* item_at(const o_vector<T>& items, const o_vector<Body>& bodies, const sf::Vector2f pos, const float tolerance)
	{
		const T* best = nullptr;
		float best_sq = 0.f;
		for (const T* item : items)
		{
			const Body* body = bodies.at(item->body_id_);
			const float dist_sq = (body->get_pos() - pos).lengthSquared();
			const float reach = body->get_radius() * tolerance;
			if (dist_sq < reach * reach && (!best || dist_sq < best_sq))
			{
				best = item;
				best_sq = dist_sq;
			}
		}
		return best;
	}
}

void World::select_at_point(const sf::Vector2f pos)
{
	selection_ = {};
	if (cell_manager_.find_cell_at_point(pos, true))
		return;
	cell_manager_.deselect_cell();

	if (const Food* f = item_at(food_manager_.get_food_vector(), bodies_, pos, cell_press_tollarance_factor))
		selection_ = { SelectionKind::Food, static_cast<int>(f->id_), f->body_id_, f->age };
	else if (const CellMatter* m = item_at(cell_manager_.get_all_cell_matter(), bodies_, pos, cell_press_tollarance_factor))
		selection_ = { SelectionKind::Matter, static_cast<int>(m->id_), m->body_id_, m->time_alive };
}

void World::clear_selection()
{
	cell_manager_.deselect_cell();
	selection_ = {};
}

void World::fill_selection_snapshot(SimSnapshot* snapshot)
{
	// a cell selected by any route (e.g. dragging) wins
	if (cell_manager_.has_selected_protozoa())
		selection_ = {};

	const Food* food = nullptr;
	const CellMatter* matter = nullptr;
	const Body* body = nullptr;
	const int id = selection_.id;

	if (selection_.kind == SelectionKind::Food)
	{
		const auto& items = food_manager_.get_food_vector();
		if (is_live(items, id) && items.at(id)->body_id_ == selection_.body_id && items.at(id)->age >= selection_.age)
		{
			food = items.at(id);
			selection_.age = food->age;
		}
		else
			selection_ = {};
	}
	else if (selection_.kind == SelectionKind::Matter)
	{
		const auto& items = cell_manager_.get_all_cell_matter();
		if (is_live(items, id) && items.at(id)->body_id_ == selection_.body_id && items.at(id)->time_alive >= selection_.age)
		{
			matter = items.at(id);
			selection_.age = matter->time_alive;
		}
		else
			selection_ = {};
	}

	if (snapshot)
	{
		if (food || matter)
			body = bodies_.at(selection_.body_id);

		// always write both: the snapshot buffers are reused
		snapshot->food_tracker.update_primitive(food ? selection_.id : -1, food, body);
		snapshot->matter_tracker.update_primitive(matter ? selection_.id : -1, matter, body);
	}
}