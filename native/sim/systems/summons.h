// Autonomous summon control (Wave 7): turrets (stationary attackers), pets (follow + attack), clones (illusions),
// and decoys (expiry + onDeath burst).
#pragma once

#include "base/base.h"
#include "sim/context.h"
#include "sim/types.h"

namespace cl::sim {

/** Updates every live Program summon (turret, pet, clone, decoy) once per tick. */
void updateSummons(base::Ref<MatchContext> ctx, base::Ref<World> world);

}  // namespace cl::sim
