// Movement blocks (mob.*). They move the owner. Mobility is priced as a defence: every use can take the owner
// out of something that would otherwise have hit (spec v3 section 8).
#pragma once

#include "base/base.h"
#include "sim/programs/types.h"

namespace cl::sim {

base::Ref<BlockSpec> mobDash();
base::Ref<BlockSpec> mobBlink();
base::Ref<BlockSpec> mobLeap();
base::Ref<BlockSpec> mobHaste();
base::Ref<BlockSpec> mobTeleport();

}  // namespace cl::sim
