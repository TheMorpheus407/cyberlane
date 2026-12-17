// Basic-attack evasion/block (def.evasion): causes incoming basic attacks to miss for a duration or hit count.
#pragma once

#include "base/base.h"
#include "sim/programs/types.h"

namespace cl::sim {

base::Ref<BlockSpec> defEvasion();

}  // namespace cl::sim
