// Untargetability (def.untargetable): cannot be targeted or newly hit by attacks, skillshots or areas, and disjoints homing shots.
#pragma once

#include "base/base.h"
#include "sim/programs/types.h"

namespace cl::sim {

base::Ref<BlockSpec> defUntargetable();

}  // namespace cl::sim
