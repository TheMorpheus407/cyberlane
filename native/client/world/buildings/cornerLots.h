#pragma once

#include "base/base.h"
#include "client/world/buildings/streetside.h"
#include "client/world/worldPlan.h"
#include "sim/content/data.h"

namespace cl::client {

/** Signed corners terminate the long rows at a lane junction or on the closed shoulder of a yard. */
void cornerLots(base::Ref<sim::MapData> map, base::Ref<WorldPlan> plan, PlaceOnPlot add);

}  // namespace cl::client
