#pragma once
#include "env_zone.h"
#include <simulation/context/sim_command.h>

struct SimSnapshot;
class Camera;

// Render-thread view state for zones.
struct EnvUi
{
	inline static int place_type = -1;      // EnvType waiting for a world click, or -1
	inline static uint32_t selected = 0;
	inline static bool show = true;
	inline static bool wants_mouse = false; // the world click belongs to a zone, not to selection
};

inline void env_send(UiContext& ctx, const CommandType type, const EnvZone& zone = {})
{
	SimCommand cmd{ .section = CommandSection::WorldEvent, .type = type };
	cmd.zone = zone;
	ctx.push(cmd);
}

// Draws the zones and handles placing, moving and resizing them.
void draw_environment_overlay(const SimSnapshot& snap, Camera& camera, UiContext& ctx);