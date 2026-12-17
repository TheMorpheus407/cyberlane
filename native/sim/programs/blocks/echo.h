// Delayed damage echo (dmg.echo): marks a target for a duration, records post-mitigation Integrity damage it takes,
// and detonates for flat damage plus a share of the recorded total when the mark ends.
// Counterplay: shields, invulnerability, stasis and damage reduction deny recorded buildup during the mark;
// `def.cleanse` with scope `all` strips the mark before detonation; stasis or shields at expiry absorb the burst.
#pragma once

#include "base/base.h"
#include "sim/programs/types.h"

namespace cl::sim {

base::Ref<BlockSpec> dmgEcho();

}  // namespace cl::sim
