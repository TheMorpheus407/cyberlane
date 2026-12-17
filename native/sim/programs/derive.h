// Deriving current stats and status flags for dirty entities in O(dirty + statuses).
#pragma once

#include "base/base.h"
#include "sim/programs/types.h"
#include "sim/types.h"

namespace cl::sim {

/** Derives a unit's current stats and flags from its base stats and its statuses. */
void deriveStats(base::Ref<Rt> rt, base::Ref<Entity> e);

/** Derives the stats of every unit whose statuses changed. Uses one linear status pass when several units are dirty. */
void flushDirty(base::Ref<Rt> rt);

}  // namespace cl::sim
