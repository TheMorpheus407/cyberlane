// Recharge sources (spec v3 section 7): what restores charges. The survey has no ids for them; they form the
// axis `rch`. Each source turns events of the match into fill (a share of one charge) and tells the price
// function how many charges per minute it can deliver at most in play, discounted by what it demands and by how
// easily the opponent can deny it. Time demands nothing and cannot be denied, so it is the most expensive.
#pragma once

#include "base/base.h"
#include "sim/programs/types.h"

namespace cl::sim {

base::Ref<BlockSpec> rchTime();
base::Ref<BlockSpec> rchHit();
base::Ref<BlockSpec> rchLastHit();
base::Ref<BlockSpec> rchTakedown();
base::Ref<BlockSpec> rchDamageTaken();
base::Ref<BlockSpec> rchDistance();
base::Ref<BlockSpec> rchStill();
base::Ref<BlockSpec> rchCover();
base::Ref<BlockSpec> rchCatch();

}  // namespace cl::sim
