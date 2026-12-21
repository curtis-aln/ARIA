#include "../cell_manager.h"


Cell* CellManager::find_cell_at_point(const sf::Vector2f mouse_position, bool make_selected_cell)
{
	// When this function is called it checks every cell in the world to see if the mouse click is within the bounds of any cell. 
	// If it finds a cell that contains the mouse position, it sets that cell as the selected cell and returns true. 
	//  bool make_selected_cell - If true, the cell that is found will be set as the selected cell.
	protozoa_tracker_.is_active = false;
	for (Cell* cell : all_cells_)
	{
		Body* body = bodies_->at(cell->body_id_);
		float dist_sq = (mouse_position - body->get_pos()).lengthSquared();

		float buffer = 0.35f; // a small n% buffer to make it easier to select cells
		float rad = body->get_radius() * (1.0f + buffer);

		if (dist_sq < rad * rad)
		{
			// We tell the cell manager which cell is selected, 
			// so it can be used in other parts of the program (like rendering debug info for the selected cell).
			if (make_selected_cell)
			{
				protozoa_tracker_.selected_id = cell->id_;
				protozoa_tracker_.is_active = true;
			}
			return cell;
		}
	}
	return nullptr;
}


const sf::Vector2f CellManager::get_selected_protozoa_pos() const
{
	// This function returns the position of the selected protozoa and 0, 0 if there is none
	if (protozoa_tracker_.selected_id != -1)
	{
		Body* body = bodies_->at(all_cells_.at(protozoa_tracker_.selected_id)->body_id_);
		return body->get_pos();
	}
	return { 0.f, 0.f };
}

const sf::Vector2f CellManager::get_cell_pos(int cell_id)
{
	return bodies_->at(all_cells_.at(cell_id)->body_id_)->get_pos();
}

const void CellManager::set_cell_pos(int cell_id, const sf::Vector2f& position)
{
	bodies_->at(all_cells_.at(cell_id)->body_id_)->set_pos(position);
}

Body* CellManager::get_cell_body(int cell_id)
{
	return bodies_->at(all_cells_.at(cell_id)->body_id_);
}


bool CellManager::are_connected(cell_idx a, cell_idx b)
{
	const TendonLinks& links = all_cells_.at(a)->tendon_links_;
	for (uint32_t i = 0; i < links.size_; ++i)
	{
		const Tendon& s = *all_tendons_.at(links.connected_tendon_ids_[i]);
		if ((s.cell_A_id == a && s.cell_B_id == b) || (s.cell_A_id == b && s.cell_B_id == a))
			return true;
	}
	return false;
}

