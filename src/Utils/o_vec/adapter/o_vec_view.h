#pragma once
// The only file (with o_vec_traits.h) that reads o_vector's members.
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>
#include "../o_vector.hpp"
#include "../model/o_vec_reports.h"

namespace ovec_debug
{
	struct OVecView
	{
		const std::vector<bool>* active = nullptr;  // per-slot flag
		std::span<const uint32_t> free_slots;        // live prefix of free_list (clamped to its size)
		std::span<const uint32_t> occupied_slots;    // live prefix of occupied_list (clamped)
		std::span<const int>      occupied_pos;
		int    active_objs = 0, free_count = 0, occupied_count = 0, array_size = 0, resize_buffering = 0;
		size_t obj_size = 0;
		ContainerBytes raw_store, indexes, active_bits, free_list, occupied_list, occupied_pos_bytes;

		// Slots that can be indexed in `active` without going out of bounds.
		int scannable() const
		{
			return std::min(array_size, active ? static_cast<int>(active->size()) : 0);
		}
	};

	namespace detail
	{
		template <class T>
		std::span<const T> live_prefix(const std::vector<T>& v, int count)
		{
			const size_t n = std::min(v.size(), static_cast<size_t>(std::max(count, 0)));
			return { v.data(), n };
		}

		template <class T>
		ContainerBytes bytes_of(const std::vector<T>& v)
		{
			return { v.size() * sizeof(T), v.capacity() * sizeof(T) };
		}

		inline ContainerBytes bits_of(const std::vector<bool>& v)
		{
			return { v.size() / 8 + 1, v.capacity() / 8 + 1 };
		}
	}

	template <class Obj>
	OVecView make_view(const o_vector<Obj>& v)
	{
		OVecView w;
		w.active = &v.active_;
		w.free_slots = detail::live_prefix(v.free_list, v.free_count);
		w.occupied_slots = detail::live_prefix(v.occupied_list, v.occupied_count);
		w.occupied_pos = { v.occupied_pos.data(), v.occupied_pos.size() };
		w.active_objs = v.active_objs;
		w.free_count = v.free_count;
		w.occupied_count = v.occupied_count;
		w.array_size = static_cast<int>(v.array_size);
		w.resize_buffering = v.resize_buffering;
		w.obj_size = sizeof(Obj);
		w.raw_store = detail::bytes_of(v.raw_object_store_);
		w.indexes = detail::bytes_of(v.all_object_indexes_);
		w.active_bits = detail::bits_of(v.active_);
		w.free_list = detail::bytes_of(v.free_list);
		w.occupied_list = detail::bytes_of(v.occupied_list);
		w.occupied_pos_bytes = detail::bytes_of(v.occupied_pos);
		return w;
	}
}