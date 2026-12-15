#pragma once

#include <SFML/Graphics/Color.hpp>
#include <SFML/Graphics/Rect.hpp>
#include <SFML/Graphics/RectangleShape.hpp>
#include <SFML/Graphics/RenderWindow.hpp>
#include <SFML/Graphics/VertexArray.hpp>
#include <SFML/System/Angle.hpp>
#include <SFML/System/Vector2.hpp>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <sstream>
#include <string>
#include "../utility.h"

inline void draw_protozoa_bounding_box(sf::Vector2f top_left, sf::Vector2f bottom_right, sf::RenderWindow& window, const sf::RenderStates& render_states = sf::RenderStates())
{
	// SFML 3.x change: sf::Lines -> sf::PrimitiveType::Lines
	sf::VertexArray lines(sf::PrimitiveType::Lines, 8);

	// Top line
	lines[0].position = top_left;
	lines[1].position = { bottom_right.x, top_left.y };

	// bottom line
	lines[2].position = bottom_right;
	lines[3].position = { top_left.x, bottom_right.y };

	// right line
	lines[4].position = bottom_right;
	lines[5].position = { bottom_right.x, top_left.y };

	// Left line
	lines[6].position = top_left;
	lines[7].position = { top_left.x, bottom_right.y };

	window.draw(lines, render_states);
}


inline void draw_protozoa_bounding_box(const sf::Rect<float>& rect, sf::RenderWindow& window, const sf::RenderStates& render_states = sf::RenderStates())
{
	// SFML 3.x change: use getPosition() and getSize()
	const sf::Vector2f pos = rect.position;
	const sf::Vector2f size = rect.size;
	draw_protozoa_bounding_box(pos, pos + size, window, render_states);
}


inline sf::VertexArray make_line(const sf::Vector2f& start_position, const sf::Vector2f& end_position, const sf::Color color = sf::Color::White)
{
	// SFML 3.x change: sf::Lines -> sf::PrimitiveType::Lines
	sf::VertexArray line(sf::PrimitiveType::Lines, 2);
	line[0] = { start_position, color };
	line[1] = { end_position, color };
	return line;
}

inline sf::Vector2u clip_to_grid(const sf::Vector2u position, const sf::Vector2u tile_size)
{
	const sf::Vector2u index(position.x / tile_size.x, position.y / tile_size.y);
	return { index.x * tile_size.x, index.y * tile_size.y };
}


inline sf::Rect<float> resize_rect(const sf::Rect<float>& rect, const sf::Vector2f resize)
{
	// SFML 3.x change: use getPosition() and getSize()
	const sf::Vector2f pos = rect.position;
	const sf::Vector2f size = rect.size;
	return sf::Rect<float>(
		pos + resize,
		size - resize * 2.0f
	);
}

inline sf::Rect<float> convert_coordinates(const sf::Vector2f& v1, const sf::Vector2f& v2) {
	const float x = std::min(v1.x, v2.x);
	const float y = std::min(v1.y, v2.y);
	const float width = std::abs(v1.x - v2.x);
	const float height = std::abs(v1.y - v2.y);

	// SFML 3.x change: Rect constructor takes position and size
	return sf::Rect<float>(sf::Vector2f(x, y), sf::Vector2f(width, height));
}


inline sf::VertexArray create_triangle(const float center_x, const float center_y,
	const float orientation, const float width, const float height)
{
	// SFML 3.x change: sf::Triangles -> sf::PrimitiveType::Triangles
	sf::VertexArray triangle(sf::PrimitiveType::Triangles, 3);

	// Calculate the vertices of the triangle based on the parameters
	const sf::Vector2f p1(center_x - width / 2, center_y + height / 2);
	const sf::Vector2f p2(center_x + width / 2, center_y + height / 2);
	const sf::Vector2f p3(center_x, center_y - height / 2);

	// Rotate the vertices based on the orientation
	const float cos_theta = std::cos(orientation);
	const float sin_theta = std::sin(orientation);

	triangle[0].position = {
		cos_theta * (p1.x - center_x) - sin_theta * (p1.y - center_y) + center_x,
		sin_theta * (p1.x - center_x) + cos_theta * (p1.y - center_y) + center_y
	};

	triangle[1].position = {
		cos_theta * (p2.x - center_x) - sin_theta * (p2.y - center_y) + center_x,
		sin_theta * (p2.x - center_x) + cos_theta * (p2.y - center_y) + center_y
	};

	triangle[2].position = {
		cos_theta * (p3.x - center_x) - sin_theta * (p3.y - center_y) + center_x,
		sin_theta * (p3.x - center_x) + cos_theta * (p3.y - center_y) + center_y
	};

	return triangle;
}


inline void rotate_triangle(sf::VertexArray& triangle, const float angle_radians)
{
	const sf::Vector2f pivot = (triangle[0].position + triangle[1].position + triangle[2].position) / 3.0f;

	for (size_t i = 0; i < 3; ++i)
	{
		const sf::Vector2f new_pos = triangle[i].position - pivot;
		const float x = new_pos.x * cos(angle_radians) - new_pos.y * sin(angle_radians);
		const float y = new_pos.x * sin(angle_radians) + new_pos.y * cos(angle_radians);
		triangle[i].position = sf::Vector2f(x, y) + pivot;
	}
}


inline sf::VertexArray make_circle(const float radius, const sf::Vector2f center, const unsigned resolution = 100) {
	// SFML 3.x change: sf::LinesStrip -> sf::PrimitiveType::LineStrip
	sf::VertexArray circle(sf::PrimitiveType::LineStrip);

	// Calculate the points around the circumference of the circle and add them to the vertex array
	for (unsigned i = 0; i <= resolution; ++i) 
	{
		const auto angle = 2 * pi * static_cast<float>(i) / static_cast<float>(resolution);
		const float x = center.x + radius * std::cos(angle);
		const float y = center.y + radius * std::sin(angle);
		circle.append(sf::Vertex(sf::Vector2f(x, y)));
	}

	return circle;
}


inline void draw_thick_line(sf::RenderWindow& window, const sf::Vector2f& point1, const sf::Vector2f& point2, 
	const float thickness = {}, const float outline_thickness = {}, const sf::Color& fill_color = {}, const sf::Color& outline_color = {})
{
	// Calculate the length and angle of the line
	const float length = std::sqrt((point1 - point2).lengthSquared());
	const float angle = std::atan2(point2.y - point1.y, point2.x - point1.x) * 180 / pi;

	// Create the rectangle shape
	sf::RectangleShape line(sf::Vector2f(length, thickness));
	line.setOrigin(sf::Vector2f(0, thickness / 2.0f));
	line.setPosition(point1);
	// SFML 3.x change: setRotation takes sf::Angle
	line.setRotation(sf::degrees(angle));
	line.setFillColor(fill_color);
	line.setOutlineColor(outline_color);
	line.setOutlineThickness(outline_thickness);

	// Draw the line
	window.draw(line);
}


inline void draw_arrow(sf::RenderWindow& window, const sf::Vector2f& start_pos, const sf::Vector2f& end_pos,
	const float thickness, const float arrow_size, const sf::Color& fill_color, const sf::Color& outline_color,
	const float outline_thickness = 0.f)
{
	const float angle = std::atan2(end_pos.y - start_pos.y, end_pos.x - start_pos.x);

	// arrowhead base; the shaft stops exactly here (no gap, no overlap)
	const sf::Vector2f arrow_tip(end_pos.x - arrow_size * std::cos(angle), end_pos.y - arrow_size * std::sin(angle));

	// skip the shaft if the arrow is shorter than its own head (it would draw backwards)
	if ((end_pos - start_pos).lengthSquared() > arrow_size * arrow_size)
		draw_thick_line(window, start_pos, arrow_tip, thickness, outline_thickness, fill_color, outline_color);

	sf::VertexArray arrow(sf::PrimitiveType::Triangles, 3);
	arrow[0].position = end_pos;
	arrow[1].position = { arrow_tip.x + arrow_size * std::cos(angle + pi / 2.f),
						  arrow_tip.y + arrow_size * std::sin(angle + pi / 2.f) };
	arrow[2].position = { arrow_tip.x + arrow_size * std::cos(angle - pi / 2.f),
						  arrow_tip.y + arrow_size * std::sin(angle - pi / 2.f) };
	for (int i = 0; i < 3; ++i)
		arrow[i].color = fill_color;
	window.draw(arrow);
}

inline void draw_direction(sf::RenderWindow& window, const sf::Vector2f& position, const sf::Vector2f& velocity, const float length,
	const float thickness, const float arrow_size, const sf::Color& fill_color, const sf::Color& outline_color)
{
	if (length == 0 || velocity.lengthSquared() == 0)
		return;

	// Calculate end position based on velocity and length
	const sf::Vector2f end_pos = position + length * velocity.normalized();

	// Draw the arrow
	draw_arrow(window, position, end_pos, thickness, arrow_size, fill_color, outline_color);
}


inline sf::Vector2f get_center(const sf::RectangleShape& rect)
{
	return rect.getTransform().transformPoint(rect.getSize() / 2.f);
}


// Function to perform linear interpolation between two colors A and B based on parameter X
inline sf::Color interpolate_colors(const sf::Color& color_a, const sf::Color& color_b, float x) {
	x = std::max(-1.0f, std::min(1.0f, x));
	const float t = (x + 1.0f) / 2.0f;

	const auto r = static_cast<std::uint8_t>(color_a.r + t * (color_b.r - color_a.r));
	const auto g = static_cast<std::uint8_t>(color_a.g + t * (color_b.g - color_a.g));
	const auto b = static_cast<std::uint8_t>(color_a.b + t * (color_b.b - color_a.b));
	const auto a = static_cast<std::uint8_t>(color_a.a + t * (color_b.a - color_a.a));
	return { r, g, b, a };
}


template<typename T>
std::string vector_to_string(const sf::Vector2<T> vec, const int dp)
{
	return "(" + denary_to_str(vec.x, dp) + ", " + denary_to_str(vec.y, dp) + ")";
}


inline sf::Vector2f interpolate_point(const sf::Vector2f& start_pos, const sf::Vector2f& end_pos, float X) {
	// Clamp X between 0 and 1 to ensure interpolation stays within the line segment
	X = std::max(0.0f, std::min(1.0f, X));
	return start_pos + X * (end_pos - start_pos);
}

inline float get_line_angle(const sf::Vector2f& start_pos, const sf::Vector2f& end_pos) {
	// Calculate the direction vector from start_pos to end_pos
	const sf::Vector2f direction = end_pos - start_pos;

	// Calculate the angle (in radians) of the direction vector relative to the positive x-axis
	const float angle_radians = std::atan2(direction.y, direction.x);

	// Convert the angle from radians to degrees
	float angle_degrees = angle_radians * (180.f / pi);

	// Normalize the angle to be in the range [0, 360)
	if (angle_degrees < 0.f) angle_degrees += 360.f;
	if (angle_degrees >= 360.f) angle_degrees = 0.f;   // tiny negative + 360 rounds to 360
	return angle_degrees;
}


// Function to find a point on the line segment pos1 to pos2
// such that the distance from this point to pos2 is distance_from_pos2
inline sf::Vector2f find_point_at_distance_from_pos2(const sf::Vector2f& pos1, const sf::Vector2f& pos2, const float distance_from_pos2) 
{
	// Calculate the direction vector from pos1 to pos2
	const sf::Vector2f dir = pos2 - pos1;

	// Calculate the length (magnitude) of the direction vector
	const float length = std::sqrt(dir.x * dir.x + dir.y * dir.y);

	if (length == 0.f) 
		return pos2;

	// Normalize the direction vector (convert it to a unit vector)
	const sf::Vector2f unit_dir = dir / length;

	// Calculate the point at the specified distance from pos2 along the line
	const sf::Vector2f point_on_line = pos2 - unit_dir * distance_from_pos2;

	return point_on_line;
}

inline void caption_frame_rate(sf::RenderWindow& window, const std::string& title, const int rendering_frame_rate)
{
	std::ostringstream oss;
	oss << title << " " << rendering_frame_rate << "fps \n";
	const std::string string_frame_rate = oss.str();
	window.setTitle(string_frame_rate);
}