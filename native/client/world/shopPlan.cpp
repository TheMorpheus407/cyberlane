#include "client/world/shopPlan.h"

#include "base/inexact.h"
#include "client/world/edgeStock.h"
#include "client/world/fields.h"
#include "client/world/random.h"

namespace cl::client {

static ShopName streetBrand(base::Ref<sim::MapData> map, double x, double y, double variant);

base::Array<ShopName> SHOPS() {
  static thread_local const base::Array<ShopName> value = {ShopName::credence, ShopName::bao,      ShopName::kestrel,
                                                           ShopName::spotless, ShopName::overvolt, ShopName::longwave};
  return value;
}

base::Ref<Bounds> boundsOf(base::Array<base::Array<double>> points) {
  const auto xs = points.map([&](base::Array<double> p) { return p[0]; });
  const auto ys = points.map([&](base::Array<double> p) { return p[1]; });
  return base::make<Bounds>({.left = base::min(xs), .right = base::max(xs), .top = base::min(ys), .bottom = base::max(ys)});
}

bool overlaps(base::Ref<Bounds> bounds, base::Array<base::Ref<Bounds>> sites) {
  return sites.some(
      [&](base::Ref<Bounds> s) { return s->right > bounds->left && s->left < bounds->right && s->bottom > bounds->top && s->top < bounds->bottom; });
}

std::tuple<double, double> bayPoint(base::Ref<StreetVolume> b, double across, double forward) {
  const double c = base::inexact::cos(b->yaw), s = base::inexact::sin(b->yaw);
  return {b->x + across * c + forward * s, b->y - across * s + forward * c};
}

base::Ref<Bounds> bayBounds(base::Ref<StreetVolume> b) {
  return boundsOf(base::Array<double>{-1, 1}.flatMap([&](double u) {
    return base::Array<double>{-1, 1}.map([&](double v) {
      const auto [x, y] = bayPoint(b, u * b->width / 2, v * b->depth / 2);
      return base::Array<double>{x, y};
    });
  }));
}

base::Array<base::Ref<Bounds>> occupiedSites(base::Ref<WorldPlan> plan, base::Record<base::Ref<KitDims>> kit) {
  return plan->placements.filter([&](base::Ref<WorldPlacement> p) { return p->solid && p->layer != Layer::wall && kit.has(p->part) && kit[p->part]; })
      .map([&](base::Ref<WorldPlacement> p) {
        return boundsOf(footprint(p, kit[p->part], 0.15).map([&](std::tuple<double, double> point) {
          const auto [x, y] = point;
          return base::Array<double>{x, y};
        }));
      });
}

static ShopName streetBrand(base::Ref<sim::MapData> map, double x, double y, double variant) {
  if (map->bases.some([&](base::Ref<sim::MapBase> b) { return base::inexact::hypot(x - b->x, y - b->y) < b->r + 5; })) return ShopName::credence;
  const auto camp = map->camps.find([&](base::Ref<sim::MapCamp> c) { return base::inexact::hypot(c->x - x, c->y - y) < 9; });
  if (camp && camp->type == "discs") return ShopName::spotless;
  if (camp && camp->type == "vendor") return ShopName::overvolt;
  return SHOPS()[1 + base::mod(variant, SHOPS().length() - 1)];
}

bool clearSilhouette(base::Ref<WorldPlan> plan, base::Ref<StreetVolume> bay) {
  const double width = bay->width, depth = bay->depth, height = bay->height;
  // Sweep the silhouette towards the far side of the fixed-pitch camera, with room for the eaves.
  bool clear = true;
  for (double u = -width / 2; clear && u <= width / 2 + 0.45; u += 0.45) {
    for (double v = -depth / 2; clear && v <= depth / 2 + 0.45; v += 0.45) {
      const auto [px, py] = bayPoint(bay, base::min(u, width / 2), base::min(v, depth / 2));
      for (double z = 0; clear && z <= (ROOF_Y + height) * 1.22 + 0.4; z += 0.4) {
        clear = sampleField(plan->walk, px, py - z) > 0.52;
      }
    }
  }
  return clear;
}

base::Array<base::Ref<ShopBay>> shopPlan(base::Ref<sim::MapData> map, base::Ref<WorldPlan> plan, base::Record<base::Ref<KitDims>> kit) {
  const base::Array<base::Ref<ShopBay>> out = {};
  const auto sites = occupiedSites(plan, kit);
  const auto rand = seededRandom(map->width * 63);
  for (const auto& p : plan->placements) {
    if (!isWallRun(p)) continue;
    const double c = base::inexact::cos(p->yaw), s = base::inexact::sin(p->yaw);
    const double depth = 1.9 + rand() * 1.25, height = 1.65 + rand() * 1.05;
    const double width = 3.6 + rand() * 2.3;
    const double offset = 0.96 + depth / 2 + base::max(0, -c) * (height + ROOF_Y) * 1.2;
    const double x = p->x - offset * s, y = p->y - offset * c;
    const auto bay = base::make<ShopBay>(
        {{.x = x, .y = y, .yaw = p->yaw, .width = width, .depth = depth, .height = height}, streetBrand(map, x, y, base::floor(rand() * 13))});
    const auto box = bayBounds(bay);
    if (box->left < 0 || box->top < 0 || box->right > map->width || box->bottom > map->height || overlaps(box, sites)) continue;
    if (!clearSilhouette(plan, bay)) continue;
    out.push(bay);
    sites.push(base::make<Bounds>({.left = box->left - 0.4, .right = box->right + 0.4, .top = box->top - 0.4, .bottom = box->bottom + 0.4}));
  }
  return out;
}

base::Array<base::Ref<RooftopPlanResult>> rooftopPlan(base::Ref<WorldPlan> plan, base::Array<base::Ref<ShopBay>> shops) {
  return shops.flatMap([&](base::Ref<ShopBay> b, double i) {
    const auto [x, y] = bayPoint(b, b->width * (base::truthy(base::mod(i, 2)) ? 0.17 : -0.17), -b->depth * 0.14);
    const auto housing = base::make<RooftopPlanResult>(
        {{.x = x, .y = y, .yaw = b->yaw, .width = b->width * 0.44, .depth = b->depth * 0.61, .height = 0.57}, b->height});
    const auto copy = base::make<RooftopPlanResult>(*housing);
    copy->height = b->height + housing->height;
    return clearSilhouette(plan, copy) ? base::Array<base::Ref<RooftopPlanResult>>{housing} : base::Array<base::Ref<RooftopPlanResult>>{};
  });
}

}  // namespace cl::client
