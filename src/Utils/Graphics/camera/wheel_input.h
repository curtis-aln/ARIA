#pragma once

#include <SFML/Window/WindowHandle.hpp>
#include <vector>


struct TouchpadDelta
{
	float pan_x = 0.f;   // content movement in pixels since the last call (content follows the fingers)
	float pan_y = 0.f;
	float zoom = 1.f;    // scale ratio since the last call, > 1 = fingers apart
};

// Windows only. Drives DirectManipulation; call once per frame before take_touchpad_delta.
void update_touchpad();
TouchpadDelta take_touchpad_delta();

// True while DirectManipulation is handling a gesture (or just did), so the legacy wheel events for it can be ignored.
bool touchpad_active();

struct WheelEvent
{
	float delta = 0.f;          // in mouse notches (120 raw units = 1)
	bool  horizontal = false;
	bool  ctrl = false;         // a trackpad pinch arrives as ctrl + wheel
	bool  shift = false;
	bool  precise = false;      // not a whole notch: a trackpad or a high resolution wheel
};

// Windows only. SFML's wheel event carries neither the modifier flags Windows attaches (which is where pinch
// comes from) nor the raw delta, so this peeks at the wheel messages and forwards them untouched.
// Call after every window create.
void install_wheel_hook(sf::WindowHandle window);

// Wheel messages received since the last call, in order. Render thread only.
std::vector<WheelEvent> take_wheel_events();