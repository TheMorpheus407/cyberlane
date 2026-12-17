#pragma once

#include "base/base.h"
#include "client/world/buildings/dimensions.h"
#include "client/world/buildings/layout.h"
#include "client/world/worldPlan.h"
#include "sim/content/data.h"

namespace cl::client {

struct Site {
  double x;
  double y;
  double yaw;
};
CL_FIELDS(Site, x, y, yaw);

using PlaceOnPlot = base::Fn<bool(base::Ref<Site> site, BuildingKind kind, double travel, double scale)>;

void washCourtShops(base::Ref<sim::MapData> map, PlaceOnPlot add, base::Array<base::Ref<BuildingPlace>> buildings);

/** Group seating at planted entrances and reserve room beside the parked service vehicles. */
void forecourtFurniture(base::Ref<sim::MapData> map, base::Ref<WorldPlan> plan, PlaceOnPlot add);

}  // namespace cl::client
