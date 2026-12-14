#pragma once

#include <SFML/System/Vector2.hpp>

#include "../imaging/image_mode.h"   // ImagingStyle

// Draws into ImGui's background list, so ImGui windows stay on top of it.
// Call once per frame on the render thread, between the ImGui new-frame call and ImGui::SFML::Render.
void draw_microscope_hud(float zoom, sf::Vector2u window_size, const ImagingStyle& style = ImagingStyle{});
void draw_imaging_label(const ImagingStyle& style, sf::Vector2u window_size);

// Call from inside any tab's draw()
void draw_microscope_hud_ui();