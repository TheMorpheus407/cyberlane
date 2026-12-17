// Health floor (def.health_floor): prevents Integrity from falling below a minimum share while active.
#pragma once

#include "base/base.h"
#include "sim/programs/types.h"

namespace cl::sim {

base::Ref<BlockSpec> defHealthFloor();

}  // namespace cl::sim
