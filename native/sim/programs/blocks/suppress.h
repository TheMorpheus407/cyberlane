// Suppress (cc.suppress): un-cleansable hard disable ignoring Control resilience; still subject to control fatigue.
#pragma once

#include "base/base.h"
#include "sim/programs/types.h"

namespace cl::sim {

base::Ref<BlockSpec> ccSuppress();

}  // namespace cl::sim
