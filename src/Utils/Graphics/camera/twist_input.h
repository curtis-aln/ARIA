#pragma once

#include <SFML/Window/WindowHandle.hpp>

// Two finger twist on a precision touchpad, read from Raw Input. Windows only; does nothing elsewhere.

// Call after every window create.
void register_twist_input(sf::WindowHandle window);

// Pass the LPARAM of every WM_INPUT message.
void handle_twist_input(long long lparam);

// Degrees the fingers have turned since the last call, clockwise positive.
float take_twist_degrees();