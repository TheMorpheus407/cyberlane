// Hit rules of a travelling shot (hit.*): what happens when it touches a unit. The resolver of a hit rule is the
// shot itself (programs/objects.ts reads the rule's numbers when the shot is launched); the price contribution
// is the number of units of value one shot is expected to reach.
#pragma once

#include "base/base.h"
#include "sim/programs/types.h"

namespace cl::sim {

base::Ref<BlockSpec> hitFirst();
base::Ref<BlockSpec> hitPierce();
base::Ref<BlockSpec> hitReturn();

}  // namespace cl::sim
