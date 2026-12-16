#pragma once

#include <cstdint>
#include <vector>

#include <SFML/System/Vector2.hpp>

#include "soft_body_contacts.h"
#include "soft_body_jelly.h"
#include "soft_body_types.h"

// Facade of the soft body effect: speed stretch, inertial jelly and contact squish. Render thread only.
// Pure function of the snapshot plus render-owned state (jelly state), no sim access.
class SoftBodySolver
{
public:
	// The parallel render arrays of one frame (all indexed like positions).
	struct Input
	{
		const std::vector<uint32_t>& ids;
		const std::vector<uint32_t>& ages;
		const std::vector<sf::Vector2f>& positions;
		const std::vector<sf::Vector2f>& velocities;
		const std::vector<float>& radii;
		uint64_t iteration;   // sim tick counter, used to detect a new sim frame
		float zoom;           // screen pixels per world unit
	};

	// Fills one deformation per cell and the contact fans. Returns false if nothing deforms this frame,
	// in which case the caller should draw plain quads.
	bool build(const Input& input, std::vector<CellDeformation>& deformations, ContactFans& fans);

private:
	soft_body::ContactFanBuilder m_contact_builder_{};
	soft_body::JellySimulator m_jelly_{};
};