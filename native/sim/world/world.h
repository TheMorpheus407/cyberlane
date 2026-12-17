// Initial world state for a match.
#pragma once

#include "base/base.h"
#include "sim/context.h"
#include "sim/types.h"

namespace cl::sim {

base::Ref<World> createWorld(base::Ref<MatchContext> ctx, double seed);

}  // namespace cl::sim
