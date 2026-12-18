#pragma once

struct CellManagerToggles
{
	// integrity damage conditions
	bool collision_integrity_damage_ = false;
	bool tendon_stress_integrity_damage = true;

	bool tendon_too_long_breakage = true;
	bool tendon_too_much_force_breakage = false;

	bool work_done_energy = true;
	bool friction_energy_loss = true;
	bool old_age_death = true;
	bool maintenance_cost = true;

	bool min_speed_tax = false;

	// newborns
	bool show_only_newborns = false;
	bool show_newborn_grid = false;

	// debugging
	bool skeleton_mode = false;  // only render tendons, no cell bodies
	bool show_connections = true;   // show tendon connections between cells
	bool show_bounding_boxes = true;  // show protozoa bounding boxes

	// other
	bool easy_reproduction = true;  // cells can reproduce through hardcoded copy paste
	bool prune_cells = true;  // cells can be removed from the simulation if there are too many

	bool show_cell_bounding_boxes = false;
	bool show_nearby = false;

	bool enable_cell_matter = true; // whether to enable cell matter (for debugging)
};