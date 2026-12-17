#pragma once

#include "base/base.h"
#include "client/world/placements.h"
#include "client/world/shopPlan.h"
#include "client/world/worldPlan.h"
#include "sim/content/data.h"

namespace cl::client {

struct Building {
  double x;
  double y;
  double bottom;
  double width;
  double depth;
  double height;
  double variant;
};
CL_FIELDS(Building, x, y, bottom, width, depth, height, variant);

base::Array<base::Ref<Building>> cityPlan(base::Ref<sim::MapData> map, base::Ref<WorldPlan> plan, base::Record<base::Ref<KitDims>> kit,
                                          base::Array<base::Ref<Bounds>> streets = {});

}  // namespace cl::client
