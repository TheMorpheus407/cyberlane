// Chaining delivery (del.chain): hits the primary target and jumps up to `jumps` times to the nearest unhit unit
// within `jumpRange`, multiplying child amounts by `falloff` on each jump.
#pragma once

#include "base/base.h"
#include "sim/programs/types.h"

namespace cl::sim {

base::Ref<BlockSpec> delChain();

}  // namespace cl::sim
