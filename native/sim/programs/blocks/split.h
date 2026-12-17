// Split fire delivery (del.split): sends extra homing bolts from the owner to nearby enemy units around the hit
// target, scaling child amounts by `share`. Designed for on-hit passives; Program `proc` controls how strongly the
// extra bolts trigger other on-hit Daemons so that on-hit effects do not multiply for free.
#pragma once

#include "base/base.h"
#include "sim/programs/runtimeTypes.h"
#include "sim/programs/types.h"
#include "sim/types.h"

namespace cl::sim {

/**
 * Secondary targets around `target` that will be struck by `del.split` on this basic attack launch (from ready
 * `trg.on_attack_hit` / `trg.chance` Daemons or `del.attack` empower riders). Returns undefined when no split fires.
 */
base::Opt<base::Array<base::Ref<Entity>>> splitVolleyTargets(base::Ref<Rt> rt, base::Ref<Entity> attacker, base::Ref<Entity> target,
                                                             base::Opt<base::Array<base::Ref<DamageInstanceRiders>>> riders);

base::Ref<BlockSpec> delSplit();

}  // namespace cl::sim
