// Tether (cc.tether): links target to the caster or origin point; if not broken by distance within `seconds`, triggers `onHold`.
#pragma once

#include "base/base.h"
#include "sim/programs/types.h"

namespace cl::sim {

base::Ref<BlockSpec> ccTether();

}  // namespace cl::sim
