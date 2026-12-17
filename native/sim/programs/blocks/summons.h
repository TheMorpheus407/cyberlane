// Wave 7 Summon blocks: wld.turret, wld.pet, wld.clone.
// All summons use kind "drone" with isSummon = true (subtypes "turret", "pet", "clone") for full view/protocol compatibility.
#pragma once

#include "base/base.h"
#include "sim/programs/types.h"

namespace cl::sim {

void checkNoSummonInDeath(base::Ref<CNode> n, base::Array<base::Ref<CNode>> nodes, base::Fn<void(std::string m)> err);

base::Ref<BlockSpec> wldTurret();
base::Ref<BlockSpec> wldPet();
base::Ref<BlockSpec> wldClone();

}  // namespace cl::sim
