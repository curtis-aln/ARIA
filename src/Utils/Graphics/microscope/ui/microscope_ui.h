#pragma once

// Dear ImGui controls for the microscope effects. Each one draws into the current window,
// so call it from inside a tab panel.
void draw_lens_ui();            // lens/        chromatic aberration, lighting, grain, depth of field, focus pull
void draw_imaging_ui();         // imaging/     contrast method and its per-mode controls
void draw_post_fx_ui();         // postfx/      focus blur and vignette
void draw_backdrop_ui();        // backdrop/    parallax depth backdrop
void draw_microscope_hud_ui();  // hud/         scale bar and magnification readout