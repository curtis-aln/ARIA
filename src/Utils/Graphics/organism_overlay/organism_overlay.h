#pragma once

struct SimSnapshot;
class Camera;

// Render thread only
struct OrganismOverlaySettings
{
	inline static bool cells = true, numbers = true, tendons = true, centre = true, grip = true;
	inline static bool rest_length = true, drive = true, cell_vel = true, relative = true, org_vel = true;
	inline static bool trail = true, nearby = true, hover = true;
	inline static int   tendon_colour = 1;      // 0 plain, 1 stress, 2 strain
	inline static float arrow_scale = 20.f;     // world units drawn per unit of velocity

	inline static int  focus_cell = -1;        // cell id being viewed, -1 = none
	inline static bool follow_cell = false;    // camera follows that cell, not the organism
};

// Call every frame between ImGui's new frame and its render.
void draw_organism_overlay(const SimSnapshot& snap, const Camera& camera);

// The checkboxes, for the Organism tab.
void draw_organism_overlay_ui();