#include "client/world/furniturePlan.h"

#include <tuple>

#include "base/inexact.h"
#include "client/world/edgeStock.h"
#include "client/world/fields.h"
#include "client/world/random.h"

namespace cl::client {

base::Array<base::Ref<StreetProp>> furniturePlan(base::Ref<sim::MapData> map, base::Ref<WorldPlan> plan, base::Record<base::Ref<KitDims>> kit,
                                                 base::Array<base::Ref<ShopBay>> shops) {
  const base::Array<base::Ref<StreetProp>> result{};
  const auto rand = seededRandom(map->height * 347);
  const auto occupied = occupiedSites(plan, kit).concat(shops.map(bayBounds));
  for (const auto& p : plan->placements) {
    if (!isWallRun(p)) continue;
    const double pick = rand();
    const auto kind = pick < 0.18 ? StreetPropKind::truck : pick < 0.47 ? StreetPropKind::bench : StreetPropKind::planter;
    const auto [width, depth, height] = kind == StreetPropKind::truck   ? std::tuple{3.0, 2.0, 2.18}
                                        : kind == StreetPropKind::bench ? std::tuple{1.9, 0.72, 0.95}
                                                                        : std::tuple{2.1, 0.95, 1.23};
    const double c = base::inexact::cos(p->yaw), s = base::inexact::sin(p->yaw);
    for (const auto& setback : base::Array<double>{0.68, 2.6}) {
      const double offset = setback + depth / 2 + base::max(0, -c) * (ROOF_Y + height);
      const auto prop = base::make<StreetProp>(
          {{.x = p->x - s * offset, .y = p->y - c * offset, .yaw = p->yaw, .width = width, .depth = depth, .height = height}, base::none, kind});
      const auto box = bayBounds(prop);
      if (box->left < 0 || box->top < 0 || box->right > map->width || box->bottom > map->height) continue;
      if (overlaps(box, occupied) || !clearSilhouette(plan, prop)) continue;
      occupied.push(base::make<Bounds>({.left = box->left - 0.65, .right = box->right + 0.65, .top = box->top - 0.4, .bottom = box->bottom + 0.4}));
      result.push(prop);
      break;
    }
  }
  return result;
}

}  // namespace cl::client
