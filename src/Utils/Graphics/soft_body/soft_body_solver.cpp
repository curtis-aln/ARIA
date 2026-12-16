#include "soft_body_solver.h"

#include "soft_body_stretch.h"

bool SoftBodySolver::build(const Input& input, std::vector<CellDeformation>& deformations, ContactFans& fans)
{
	bool any = soft_body::build_speed_stretch(input.velocities, input.radii, input.zoom, deformations);

	m_contact_builder_.build(input.positions, input.radii, input.zoom, fans);
	any = any || fans.any;

	const bool jelly_active = m_jelly_.step(input.ids, input.ages, input.velocities, input.radii,
		input.iteration, input.zoom, deformations);
	return any || jelly_active;
}