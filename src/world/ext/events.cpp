#include "../world.h"

#include <persistence/world_serializer.h>


bool World::handle_mouse_click(const sf::Vector2f mouse_position)
{
	return cell_manager_.find_cell_at_point(mouse_position, true) != nullptr;
}

void World::keyboardEvents(const sf::Keyboard::Key& event_key_code)
{
	CellManagerToggles& cell_toggles = cell_manager_.toggles_;
	switch (event_key_code)
	{
	case sf::Keyboard::Key::G: // Toggle the drawing of the cell grid
		world_toggles.draw_collision_grid = !world_toggles.draw_collision_grid;
		break;

	case sf::Keyboard::Key::C: // Show collisions if not in debug mode else show connections between cells
		if (world_toggles.debug_mode)
			cell_toggles.show_connections = !cell_toggles.show_connections;
		else
			world_toggles.toggle_collisions = !world_toggles.toggle_collisions;
		break;

	case sf::Keyboard::Key::F: // Toggle the drawing of the food grid
		world_toggles.draw_food_grid = !world_toggles.draw_food_grid;
		break;

	case sf::Keyboard::Key::D: // Toggle debug mode
		world_toggles.debug_mode = !world_toggles.debug_mode;
		break;

	case sf::Keyboard::Key::T: // Toggle the tracking of statistics, in some cases can speed up simulation
		world_toggles.track_statistics = !world_toggles.track_statistics;
		break;

	case sf::Keyboard::Key::K: // This hides the graphical circles of the selected organism but still shows stats on its body
		if (world_toggles.debug_mode)
			cell_toggles.skeleton_mode = !cell_toggles.skeleton_mode;
		break;

	case sf::Keyboard::Key::B: // Toggle the drawing of bounding boxes around protozoa, only works in debug mode
		if (world_toggles.debug_mode)
			cell_toggles.show_bounding_boxes = !cell_toggles.show_bounding_boxes;
		break;

	default:
		break;
	}
}



void World::handle_right_click(WorldBorder& spawn_area)
{
	const auto& center = spawn_area.center_;
	const float rad = statistics_.mouse_radius;
	const float intensity = statistics_.mouse_intensity;
	const bool  do_cells = world_toggles.mouse_rem_cells;
	const bool  do_food = world_toggles.mouse_rem_food;

	constexpr float intensity_force_multip = 100.f;


	switch (statistics_.mouse_mode)
	{
	case -1: // drag selected cell
		cell_manager_.find_cell_at_point(center, true);
		dragging = true;
		break;


	case 0: // Add
		for (int i = 0; i < static_cast<int>(intensity); i++)
		{
			if (do_cells) cell_manager_.create_new_protozoa(1, &spawn_area);
			if (do_food)  food_manager_.create_food_pool(1, &spawn_area);
		}
		break;

	case 1: // Remove
		if (do_cells) cell_manager_.remove_cells_in_radius(center, rad);
		if (do_food)  food_manager_.remove_food_in_area(center, rad);
		break;

	case 2: // Attract
		if (do_cells) cell_manager_.influence_cell_velocities_in_radii(center, rad, intensity * intensity_force_multip);
		if (do_food)  food_manager_.influence_food_velocities_in_radii(center, rad, intensity * intensity_force_multip);
		break;

	case 3: // Repel
		if (do_cells) cell_manager_.influence_cell_velocities_in_radii(center, rad, -intensity * intensity_force_multip);
		if (do_food)  food_manager_.influence_food_velocities_in_radii(center, rad, -intensity * intensity_force_multip);
		break;
	}
}




int World::check_mouse_press(const ProtozoaTracker& protozoa, const sf::Vector2f mousePosition, const bool tolerance_check) const
{
	/* Check if the mouse is pressing on any cell returns -1 if no cell is pressed */
	for (const Cell& cell : protozoa.cells)
	{
		const Body* body = bodies_.at(cell.body_id_);
		const float dist_sq = (body->get_pos() - mousePosition).lengthSquared();

		const float rad = body->get_radius() * cell_press_tollarance_factor;
		if (dist_sq < rad * rad)
			return cell.body_id_;
	}

	return -1;
}

void World::handle_world_event(SimCommand& cmd)
{
	ARIA_ASSERT_ROLE(Sim);

	switch (cmd.type)
	{
	case CommandType::SetWorldToggle:
		set_toggle_byte(world_toggles, cmd.int_val, cmd.bool_val);
		break;

	case CommandType::ResetSimulation:
		reset_world();
		break;


	case CommandType::SaveWorld:
	case CommandType::LoadWorld:
		WorldSerializer::last_ok = cmd.type == CommandType::SaveWorld
			? WorldSerializer::save(*this, cmd.path)
			: WorldSerializer::load(*this, cmd.path);
		++WorldSerializer::done;
		break;


	case CommandType::SelectAtPoint:
		select_at_point(cmd.position);
		break;

	case CommandType::DeselectCell:
		clear_selection();
		break;

	case CommandType::SetWorldRadius:
		bounds_radius = cmd.float_val;
		//world_circular_bounds_.set_radius(bounds_radius);
		//world_rect_bounds_ = { { 0.f, 0.f },{ bounds_radius * 2.f, bounds_radius * 2.f } };
		world_renderer_.world_border_renderer_.setRadius(bounds_radius);
		world_renderer_.world_border_renderer_.setPosition({ max_bounds_radius - bounds_radius, max_bounds_radius - bounds_radius });
		break;


	case CommandType::TogglePause:
		world_toggles.paused = !world_toggles.paused;
		if (!world_toggles.paused) world_toggles.m_tick_frame_time = false;
		break;

	case CommandType::StepOnce:
		world_toggles.m_tick_frame_time = true;
		world_toggles.paused = true;
		break;

	case CommandType::KeyShortcut:
		keyboardEvents(static_cast<sf::Keyboard::Key>(cmd.int_val));
		break;

	case CommandType::SetInfluenceRadius:
		statistics_.mouse_radius = cmd.float_val;
		break;

	case CommandType::SetMouseIntensity:
		statistics_.mouse_intensity = cmd.int_val;
		break;

	case CommandType::SetSubIterations:
		WorldSettings::tick_sim_multiplier = cmd.int_val;
		break;

	case CommandType::SetCellGridResolution:
		//m_world_.get_spatial_grid()->change_cell_dimsensions(cmd.int_val, cmd.int_val);
		//m_world_.update_spatial_renderers();
		break;

	case CommandType::SetFoodGridResolution:
		//m_world_.get_food_spatial_grid()->change_cell_dimsensions(cmd.int_val, cmd.int_val);
		//m_world_.update_spatial_renderers();
		break;

	case CommandType::AddZone:
	case CommandType::UpdateZone:
	case CommandType::RemoveZone:
	case CommandType::ClearZones:
		handle_env_command(cmd);
		break;
	}

}
