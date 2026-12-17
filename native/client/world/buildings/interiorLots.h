#pragma once

#include "base/base.h"
#include "client/world/buildings/layout.h"
#include "client/world/buildings/streetside.h"
#include "sim/content/data.h"

namespace cl::client {

/** One surviving corner apartment marks the home-side service district. Other blocks have their own roofline. */
void heritageCorner(base::Ref<sim::MapData> map, PlaceOnPlot add);

void interiorLots(base::Ref<sim::MapData> map, base::Array<base::Ref<BuildingPlace>> places, PlaceOnPlot add);

}  // namespace cl::client
