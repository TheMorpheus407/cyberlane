#pragma once

#include "base/base.h"
#include "client/world/buildings/dimensions.h"
#include "client/world/placements.h"
#include "client/world/shopPlan.h"
#include "client/world/worldPlan.h"
#include "sim/content/data.h"

namespace cl::client {

struct BuildingPlace : StreetVolume {
  BuildingKind kind;
  double bottom;
};
CL_FIELDS_EXTENDS(BuildingPlace, StreetVolume, kind, bottom);

base::Array<base::Ref<BuildingPlace>> buildingPlaces(base::Ref<sim::MapData> map, base::Ref<WorldPlan> plan, base::Record<base::Ref<KitDims>> kit,
                                                     base::Array<base::Ref<ShopBay>> shops);

}  // namespace cl::client
