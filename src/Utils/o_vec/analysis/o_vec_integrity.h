#pragma once
#include "../adapter/o_vec_view.h"

namespace ovec_debug
{
	// Runs every Obj-independent check. Pure: no printing, no mutation.
	// The id_-vs-slot check needs Obj and lives in the facade.
	IntegrityReport check_integrity(const OVecView& v);
}