#include "o_vec_memory.h"

namespace ovec_debug
{
	MemoryReport estimate_memory(const OVecView& v)
	{
		MemoryReport m;
		m.raw_store = v.raw_store;
		m.indexes = v.indexes;
		m.active_bits = v.active_bits;
		m.free_list = v.free_list;
		m.occupied_list = v.occupied_list;
		m.occupied_pos = v.occupied_pos_bytes;

		for (const ContainerBytes* c : { &m.raw_store, &m.indexes, &m.active_bits,
										 &m.free_list, &m.occupied_list, &m.occupied_pos })
		{
			m.used += c->used;
			m.reserved += c->reserved;
		}
		m.wasted = static_cast<size_t>(v.free_count) * v.obj_size;
		return m;
	}
}