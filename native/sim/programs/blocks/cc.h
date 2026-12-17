// Crowd control and displacement (cc.*). Control lands on Operatives, Drones and neutrals; structures are immune.
// Besides its own value every control effect has a `lock`: how completely it keeps its target from dodging.
// The price function uses that to raise the value of dodgeable deliveries elsewhere in the build.
#pragma once

#include "base/base.h"
#include "sim/programs/types.h"

namespace cl::sim {

base::Ref<BlockSpec> ccSlow();
base::Ref<BlockSpec> ccStun();
base::Ref<BlockSpec> ccRoot();
base::Ref<BlockSpec> ccAirborne();
base::Ref<BlockSpec> ccSilence();
base::Ref<BlockSpec> ccKnockback();
base::Ref<BlockSpec> ccPull();

}  // namespace cl::sim
