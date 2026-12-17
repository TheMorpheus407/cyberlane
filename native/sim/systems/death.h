// Deaths of a tick, in id order: state changes, rewards, and the end of the match.
#pragma once

#include "base/base.h"
#include "sim/context.h"
#include "sim/types.h"

namespace cl::sim {

void resolveDeaths(base::Ref<MatchContext> ctx, base::Ref<World> world);

}  // namespace cl::sim
