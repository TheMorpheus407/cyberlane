// Damage blocks (dmg.*). Amounts are read when the effect resolves (v2 section 53): stats are the owner's
// current ones, percentages use the target's Integrity at that moment, every tick of damage over time reads again.
#pragma once

#include "base/base.h"
#include "sim/programs/types.h"

namespace cl::sim {

base::Ref<BlockSpec> dmgDirect();
base::Ref<BlockSpec> dmgDot();
base::Ref<BlockSpec> dmgExecute();

}  // namespace cl::sim
