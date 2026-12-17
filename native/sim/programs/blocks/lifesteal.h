// Life drain (def.lifesteal): heals the unit for a share of post-mitigation Integrity damage it deals from the
// chosen damage sources (basic attacks, Programs, Daemons, damage over time). Works as an always-on standing
// passive, a toggle, or a timed buff.
#pragma once

#include "base/base.h"
#include "sim/programs/types.h"

namespace cl::sim {

base::Ref<BlockSpec> defLifesteal();

}  // namespace cl::sim
