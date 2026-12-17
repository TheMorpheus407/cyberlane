// World objects (wld.*): zones, auras and traps. They are entities, so they pass through the vision filter like
// everything else. A live zone reserves the price of the Program that made it (systems/transaction.ts).
#pragma once

#include "base/base.h"
#include "sim/programs/types.h"

namespace cl::sim {

base::Ref<BlockSpec> wldZone();

base::Ref<BlockSpec> wldTrap();

}  // namespace cl::sim
