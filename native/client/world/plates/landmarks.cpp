#include "client/world/plates/landmarks.h"

#include "base/inexact.h"
#include "client/world/fields.h"
#include "client/world/shopPlan.h"

namespace cl::client {

base::Array<base::Ref<WashCourtCountersResult>> washCourtCounters(base::Ref<sim::MapData> map, base::Ref<WorldPlan> plan) {
  const base::Array<base::Ref<WashCourtCountersResult>> result{};
  for (const auto& yard : map->camps.filter([&](base::Ref<sim::MapCamp> c) { return c->type == "discs"; })) {
    const double side = yard->side == sim::TeamName::A ? -1 : 1;
    for (const auto& [offset, north] : base::Array<std::tuple<double, double>>{
             {6.2, 3.6}, {6.8, 4.3}, {7.4, 4.6}, {8.0, 5.0}, {5.2, 5.5}, {4.9, 6.1}, {4.5, 6.8}, {4.5, 7.8}, {15.7, 5.5}, {16.45, 5.5}}) {
      const auto bay = base::make<WashCourtCountersResult>(
          {{{.x = yard->x + side * offset, .y = yard->y - north, .yaw = side * 0.16, .width = 3.56, .depth = 1.68, .height = 2.52},
            0.08,
            "bao",
            base::none,
            ShopName::bao,
            ProxyCounter::bao},
           true});
      if (!base::Array<double>{-1, -0.5, 0, 0.5, 1}.every([&](double u) {
            return base::Array<double>{-1, 0, 1}.every([&](double v) {
              const auto [x, z] = bayPoint(bay, u * 1.8, v * 0.95);
              return base::min(sampleField(plan->walk, x, z), sampleField(plan->walk, x, z - 1.8)) > 0.28;
            });
          }))
        continue;
      result.push(bay);
      break;
    }
  }
  return result;
}

base::Array<base::Ref<Landmark>> yardLandmarks(base::Ref<sim::MapData> map, base::Ref<WorldPlan> plan) {
  const base::Array<base::Ref<Landmark>> result{};
  for (const auto& site : map->camps) {
    const std::string brand = site->type == "discs" ? "spotless" : site->type == "vendor" ? "overvolt" : site->type == "hounds" ? "holdfast" : "bao";
    for (const auto& direction : base::Array<double>{-1.18, 1.18, -0.86, 0.86, -0.49, 0.49, 0, -1.7, 1.7, 2.4, -2.4, base::inexact::PI}) {
      bool found = false;
      for (const auto& setback : base::Array<double>{6.7, 7.5, 8.5, 9.5, 10.5}) {
        const double angle = site->side == sim::TeamName::A ? direction : -direction;
        const double scale = base::abs(direction) > 1.2 ? 0.68 : 1;
        const auto b = base::make<Landmark>({{{.x = site->x + base::inexact::sin(angle) * setback,
                                               .y = site->y - base::inexact::cos(angle) * setback,
                                               .yaw = -angle * 0.3,
                                               .width = 4.8 * scale,
                                               .depth = 2.3 * scale,
                                               .height = 2.45 * scale},
                                              0.02,
                                              brand,
                                              base::none,
                                              brand == "holdfast" ? base::Opt<ShopName>{} : base::enumFrom<ShopName>(brand),
                                              site->type == "discs"            ? base::Opt<ProxyCounter>{}
                                              : site->type == "vendor"         ? ProxyCounter::vendor
                                              : site->type == "hounds"         ? ProxyCounter::salvage
                                              : base::endsWith(site->id, ".3") ? ProxyCounter::bao
                                                                               : ProxyCounter::charge},
                                             site->id});
        if (result.some([&](base::Ref<Landmark> l) { return base::inexact::hypot(l->x - b->x, l->y - b->y) < 5.6; })) continue;
        bool clear = true;
        for (double u = -3; u <= 3 && clear; u += 0.4)
          for (double v = -3.4; v <= 1.6; v += 0.4) {
            const auto [x, z] = bayPoint(b, u * scale, v * scale);
            if (sampleField(plan->walk, x, z) < 0.38) {
              clear = false;
              break;
            }
          }
        if (!clear) continue;
        result.push(b);
        found = true;
        break;
      }
      if (found) break;
    }
  }
  return result;
}

}  // namespace cl::client
