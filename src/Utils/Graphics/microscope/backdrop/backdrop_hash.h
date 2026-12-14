#pragma once

#include <cstdint>

namespace backdrop_hash
{
	constexpr std::uint64_t mix(std::uint64_t x)
	{
		x ^= x >> 30;
		x *= 0xbf58476d1ce4e5b9ull;
		x ^= x >> 27;
		x *= 0x94d049bb133111ebull;
		return x ^ (x >> 31);
	}

	// Same inputs give the same seed on every run, so tiles are regenerated instead of stored.
	constexpr std::uint64_t tile_seed(const std::int64_t tx, const std::int64_t ty, const int layer,
		const int octave, const int slot)
	{
		std::uint64_t h = mix(0x9e3779b97f4a7c15ull + static_cast<std::uint64_t>(layer));
		h = mix(h ^ static_cast<std::uint64_t>(static_cast<std::int64_t>(octave)));
		h = mix(h ^ static_cast<std::uint64_t>(tx));
		h = mix(h ^ static_cast<std::uint64_t>(ty));
		return mix(h + static_cast<std::uint64_t>(slot));
	}
}

// splitmix64 stream: one seed per tile slot, a handful of floats drawn from it.
class BackdropRng
{
	std::uint64_t m_state_;

public:
	explicit constexpr BackdropRng(const std::uint64_t seed) : m_state_(seed) {}

	float next() // [0, 1)
	{
		m_state_ += 0x9e3779b97f4a7c15ull;
		return static_cast<float>(backdrop_hash::mix(m_state_) >> 40) * (1.f / 16777216.f);
	}

	float range(const float lo, const float hi) { return lo + (hi - lo) * next(); }
};
