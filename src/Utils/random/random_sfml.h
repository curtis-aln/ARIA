#pragma once

#include <cmath>
#include <cstdint>
#include <type_traits>

#include <SFML/Graphics/Color.hpp>
#include <SFML/Graphics/Rect.hpp>
#include <SFML/System/Vector2.hpp>
#include <SFML/System/Vector3.hpp>

#include "random.h"

namespace Random
{
    // random SFML::Vector<Type>
    inline sf::Color rand_color(const sf::Vector3<int> rgb_min = { 0, 0, 0 },
        const sf::Vector3<int> rgb_max = { 255, 255, 255 })
    {
        return {
            static_cast<std::uint8_t>(rand_range(rgb_min.x, rgb_max.x)), // red value
            static_cast<std::uint8_t>(rand_range(rgb_min.y, rgb_max.y)), // green value
            static_cast<std::uint8_t>(rand_range(rgb_min.z, rgb_max.z))  // blue value
        };
    }

    template<typename Type>
    sf::Vector2<Type> rand_vector(const Type min, const Type max)
    {
        return { rand_range(min, max), rand_range(min, max) };
    }

    template<typename Type>
    sf::Vector2<Type> rand_pos_in_rect(const sf::Rect<Type>& rect)
    {
        // integer rand_range is inclusive, so stop one short of the far edge
        constexpr Type edge = std::is_integral_v<Type> ? Type(1) : Type(0);
        return { rand_range(rect.position.x, rect.position.x + rect.size.x - edge),
                 rand_range(rect.position.y, rect.position.y + rect.size.y - edge) };
    }

    template<typename Type>
    sf::Vector2<Type> rand_position_in_circle(const sf::Vector2<Type>& center, float radius)
    {
        static_assert(std::is_floating_point_v<Type>, "rand_position_in_circle needs a floating-point Type");

        float u = rand01_float(); // [0,1]
        float v = rand01_float(); // [0,1]

        float r = radius * std::sqrt(u);
        float theta = 2.0f * 3.1415926535f * v;

        return {
            center.x + r * std::cos(theta),
            center.y + r * std::sin(theta)
        };
    }
}