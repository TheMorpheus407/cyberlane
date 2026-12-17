#pragma once

#include <tuple>

#include "base/base.h"
#include "client/world/placements.h"
#include "client/world/worldPlan.h"
#include "sim/content/data.h"

namespace cl::client {

CL_ENUM(ShopName, credence, bao, kestrel, spotless, overvolt, longwave);
base::Array<ShopName> SHOPS();

struct StreetVolume {
  double x;
  double y;
  double yaw;
  double width;
  double depth;
  double height;
};
CL_FIELDS(StreetVolume, x, y, yaw, width, depth, height);

struct ShopBay : StreetVolume {
  ShopName brand;
};
CL_FIELDS_EXTENDS(ShopBay, StreetVolume, brand);

struct Bounds {
  double left;
  double right;
  double top;
  double bottom;
};
CL_FIELDS(Bounds, left, right, top, bottom);

base::Ref<Bounds> boundsOf(base::Array<base::Array<double>> points);
bool overlaps(base::Ref<Bounds> bounds, base::Array<base::Ref<Bounds>> sites);
std::tuple<double, double> bayPoint(base::Ref<StreetVolume> b, double across, double forward);
base::Ref<Bounds> bayBounds(base::Ref<StreetVolume> b);
base::Array<base::Ref<Bounds>> occupiedSites(base::Ref<WorldPlan> plan, base::Record<base::Ref<KitDims>> kit);
bool clearSilhouette(base::Ref<WorldPlan> plan, base::Ref<StreetVolume> bay);
base::Array<base::Ref<ShopBay>> shopPlan(base::Ref<sim::MapData> map, base::Ref<WorldPlan> plan, base::Record<base::Ref<KitDims>> kit);

struct RooftopPlanResult : StreetVolume {
  double base_;
};
CL_FIELDS_EXTENDS(RooftopPlanResult, StreetVolume, base_);

base::Array<base::Ref<RooftopPlanResult>> rooftopPlan(base::Ref<WorldPlan> plan, base::Array<base::Ref<ShopBay>> shops);

}  // namespace cl::client
