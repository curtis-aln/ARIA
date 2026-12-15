#pragma once
#include <cstdint>

// The one place that says "which slot is this object in".
// Specialise for an Obj that uses o_vec_index instead of id_:
//   template <> struct OVecTraits<MyObj> { static uint32_t slot_of(const MyObj& o) { return o.o_vec_index; } };
template <class Obj>
struct OVecTraits
{
	static uint32_t slot_of(const Obj& o) { return o.id_; }
};