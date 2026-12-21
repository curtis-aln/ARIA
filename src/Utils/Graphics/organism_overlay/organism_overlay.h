#pragma once

struct SimSnapshot;
class Camera;

// Render thread only
struct OrganismOverlaySettings
{
	inline static bool cells = true, numbers = false, tendons = true, centre = true, grip = true;
	inline static bool rest_length = false, drive = false, cell_vel = false, relative = false, org_vel = false;
	inline static bool trail = false, nearby = false, hover = true;
	inline static int   tendon_colour = 1;      // 0 plain, 1 stress, 2 strain
	inline static float arrow_scale = 20.f;     // world units drawn per unit of velocity
};

// Call every frame between ImGui's new frame and its render.
void draw_organism_overlay(const SimSnapshot& snap, const Camera& camera);

// The checkboxes, for the Organism tab.
void draw_organism_overlay_ui();