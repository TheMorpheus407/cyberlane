// Death timers, respawn in the base, and regeneration of Integrity, Bandwidth and Energy.
#pragma once

#include "base/base.h"
#include "sim/content/rules.h"
#include "sim/context.h"
#include "sim/types.h"

namespace cl::sim {

/** Respawn delay in ticks for a death at `tick`: base plus a step per full minute of match time, capped. */
double respawnDelay(base::Ref<Rules> rules, double tick);

bool inOwnBase(base::Ref<MatchContext> ctx, base::Ref<Entity> e);

void updateRespawns(base::Ref<MatchContext> ctx, base::Ref<World> world);

/** Operatives regenerate slowly everywhere and quickly inside their own base (v2 section 13: all three pools). */
void regenerate(base::Ref<MatchContext> ctx, base::Ref<World> world);

}  // namespace cl::sim
