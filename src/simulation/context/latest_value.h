#pragma once
#include <mutex>
#include <SFML/Graphics/Rect.hpp>
#include <SFML/System/Vector2.hpp>

template <typename T>
class LatestValue
{
public:
	void store(const T& value) { std::lock_guard lock(mutex_); value_ = value; }
	[[nodiscard]] T load() const { std::lock_guard lock(mutex_); return value_; }
private:
	mutable std::mutex mutex_;
	T value_{};
};

// render -> sim, written once per render frame
struct InputState
{
	sf::Vector2f world_mouse{};
	sf::FloatRect visible_world{};   // already padded by the largest cell radius
	float zoom = 1.f;
	bool  right_down = false;
	// render-owned stats, forwarded so the UI keeps reading snap.sim_stats unchanged
	float rendering_frame_rate = 0.f;
	float max_frame_rate_rendering = 0.f;
	float total_time_elapsed = 0.f;
};