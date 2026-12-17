// Wave 4 Condition blocks: cnd.target_status, cnd.facing, cnd.isolation, cnd.line_of_sight, cnd.distance, cnd.terrain.
// All six evaluate synchronously at resolution time and branch into `then` or `else`.
#pragma once

#include "base/base.h"
#include "sim/programs/types.h"

namespace cl::sim {

base::Ref<BlockSpec> cndTargetStatus();
base::Ref<BlockSpec> cndFacing();
base::Ref<BlockSpec> cndIsolation();
base::Ref<BlockSpec> cndLineOfSight();
base::Ref<BlockSpec> cndDistance();
base::Ref<BlockSpec> cndTerrain();

}  // namespace cl::sim
