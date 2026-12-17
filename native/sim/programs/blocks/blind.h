// Blind (cc.blind): causes the target's basic attacks to miss for a duration.
#pragma once

#include "base/base.h"
#include "sim/programs/types.h"

namespace cl::sim {

base::Ref<BlockSpec> ccBlind();

}  // namespace cl::sim
