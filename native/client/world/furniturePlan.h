#pragma once

#include "base/base.h"
#include "client/world/placements.h"
#include "client/world/shopPlan.h"
#include "client/world/worldPlan.h"
#include "sim/content/data.h"

namespace cl::client {

CL_ENUM(StreetPropKind, planter, bench, truck);

struct StreetProp : StreetVolume {
  base::Opt<double> elevation = base::none;
  StreetPropKind kind;
};
CL_FIELDS_EXTENDS(StreetProp, StreetVolume, elevation, kind);

base::Array<base::Ref<StreetProp>> furniturePlan(base::Ref<sim::MapData> map, base::Ref<WorldPlan> plan, base::Record<base::Ref<KitDims>> kit,
                                                 base::Array<base::Ref<ShopBay>> shops);

}  // namespace cl::client
