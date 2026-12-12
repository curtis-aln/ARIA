#pragma once
#include <cassert>
#include <cstdint>

enum class ThreadRole : std::uint8_t { Unknown, Render, Sim, Worker };
inline thread_local ThreadRole t_role = ThreadRole::Unknown;
#define ARIA_ASSERT_ROLE(role) assert(t_role == ThreadRole::role)