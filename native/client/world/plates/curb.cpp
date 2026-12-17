#include "client/world/plates/curb.h"

#include <string>
#include <tuple>

#include "client/world/fields.h"
#include "client/world/plates/laneSection.h"

namespace cl::client {

/** Allow room on the apron for the roof silhouette as seen from the match camera. */
base::Array<base::Ref<CurbFurnitureResult>> curbFurniture(base::Ref<sim::MapData> map, base::Ref<WorldPlan> plan) {
  const base::Array<base::Ref<CurbFurnitureResult>> result{};
  for (const auto& lane : map->lanes) {
    for (const auto& [offset, kind] :
         base::Array<std::tuple<double, std::string>>{{-49, "planter"}, {-38, "planter"}, {-17, "vehicle"}, {17, "vehicle"}, {41, "planter"}}) {
      const double x = map->width / 2 + offset;
      const auto section = laneSection(lane, x);
      if (!section) continue;
      const double z = (*section)->z;
      const double width = kind == "vehicle" ? 3.8 : 3.1;
      const double depth = kind == "vehicle" ? 1.85 : 0.95;
      const double height = kind == "vehicle" ? 1.75 : 0.93;
      for (double north = z - 4; north > z - 17; north -= 0.25) {
        const bool clear = base::Array<double>{-1, -0.5, 0, 0.5, 1}.every([&](double u) {
          return base::Array<double>{-1, 0, 1}.every([&](double v) {
            const double px = x + u * (width / 2 + 0.15), pz = north + v * depth / 2;
            return base::min(sampleField(plan->walk, px, pz), sampleField(plan->walk, px, pz - height)) > 0.25;
          });
        });
        if (clear) {
          result.push(base::make<CurbFurnitureResult>(
              {{{.x = x, .y = north, .yaw = 0, .width = width, .depth = depth, .height = height}, 0.03, kind}, true}));
          break;
        }
      }
    }
  }
  return result;
}

}  // namespace cl::client
