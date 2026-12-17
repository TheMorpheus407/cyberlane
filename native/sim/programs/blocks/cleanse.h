// Cleanse (def.cleanse): removes hostile crowd control and optionally debuffs, with optional brief CC immunity.
#pragma once

#include "base/base.h"
#include "sim/programs/types.h"

namespace cl::sim {

base::Ref<BlockSpec> defCleanse();

}  // namespace cl::sim
