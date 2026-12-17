// Wave 6 Mobility blocks: mob.grapple, mob.return, mob.swap, mob.terrain_pass, mob.carry_ally, mob.portal.
// All six belong to the mobility axis (blocked by cc.ground) and state explicit counterplay.
#pragma once

#include "base/base.h"
#include "sim/programs/types.h"

namespace cl::sim {

base::Ref<BlockSpec> mobGrapple();
base::Ref<BlockSpec> mobReturn();
base::Ref<BlockSpec> mobSwap();
base::Ref<BlockSpec> mobTerrainPass();
base::Ref<BlockSpec> mobCarryAlly();

/** Seconds between a portal pair opening and its pads carrying whoever stands on them. */
inline constexpr double PORTAL_ARM_SECONDS = 0.5;

base::Ref<BlockSpec> mobPortal();

}  // namespace cl::sim
