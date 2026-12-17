// Ground (cc.ground): prevents all mobility Programs (dash, leap, blink, teleport, grapple, swap, portal).
#pragma once

#include "base/base.h"
#include "sim/programs/types.h"

namespace cl::sim {

base::Ref<BlockSpec> ccGround();

}  // namespace cl::sim
