#include "client/world/plates/commercial.h"

#include "client/world/fields.h"
#include "client/world/plates/laneSection.h"
#include "client/world/plates/proxies.h"
#include "client/world/shopPlan.h"
#include "client/world/worldPlan.h"
#include "sim/content/data.h"

namespace cl::client {

/** Two neighbours flank a lane junction. The survey locates a closed frontage on either side. */
base::Array<base::Ref<CommercialBaysResult>> commercialBays(base::Ref<sim::MapData> map, base::Ref<WorldPlan> plan) {
  const base::Array<base::Ref<CommercialBaysResult>> result{};
  for (const auto& lane : map->lanes) {
    const auto offsets = map->lanes.length() == 1 ? base::Array<double>{-30, -10.8, 10.8, 30} : base::Array<double>{-10.8, 10.8};
    for (const auto& offset : offsets) {
      const double x = map->width / 2 + offset;
      const auto section = laneSection(lane, x);
      if (!section) continue;
      const double z = section->z;
      const double yaw = section->yaw;
      for (double north = z - 3; north > z - 17; north -= 0.2) {
        if (sampleField(plan->walk, x, north) < 0.55) continue;
        const ShopName sign = offset < 0 ? ShopName::kestrel : ShopName::longwave;
        const auto bay = base::make<CommercialBaysResult>(
            {{{.x = x, .y = north - 1.35, .yaw = yaw, .width = 4.6, .depth = 2.7, .height = 2.9}, 0.025, base::str(sign), base::none, sign},
             base::str(sign)});
        if (!base::Array<double>{-1, -0.5, 0, 0.5, 1}.every([&](double u) {
              return base::Array<double>{-1, 0, 1}.every([&](double v) {
                const auto [px, pz] = bayPoint(bay, u * bay->width / 2, v * bay->depth / 2);
                return sampleField(plan->walk, px, pz) > 0.2 && sampleField(plan->walk, px, pz - 2.1) > 0.2;
              });
            }))
          continue;
        result.push(bay);
        break;
      }
    }
  }
  return result;
}

}  // namespace cl::client
