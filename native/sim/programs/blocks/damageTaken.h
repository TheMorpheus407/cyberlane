// Reactive trigger (trg.on_damage_taken): fires on the enemy attacker whenever the owner takes damage from one of
// the named sources. Direct damage dealt by its children carries source kind "reflect" so two reactive Daemons
// cannot loop against each other.
#pragma once

#include "base/base.h"
#include "sim/programs/types.h"

namespace cl::sim {

base::Ref<BlockSpec> trgOnDamageTaken();

}  // namespace cl::sim
