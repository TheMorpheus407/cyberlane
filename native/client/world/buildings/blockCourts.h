#pragma once

#include "base/base.h"
#include "client/world/buildings/streetside.h"
#include "sim/content/data.h"

namespace cl::client {

/** Rear streets share a building line. A utility or garden court breaks up each group of houses. */
void blockCourts(base::Ref<sim::MapData> map, PlaceOnPlot add);

}  // namespace cl::client
