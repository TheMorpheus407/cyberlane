#include "client/world/accessPlan.h"

#include <tuple>

#include "base/inexact.h"
#include "client/world/floorClearance.h"

namespace cl::client {

base::Array<base::Ref<AccessCover>> accessPlan(base::Ref<sim::MapData> map, base::Ref<StreetPlan> routes, base::Ref<Field> walk) {
  const base::Array<base::Ref<AccessCover>> covers{};
  const auto inBaseBay = [&](double x, double y, double pad) {
    for (const auto& b : map->bases) {
      const bool isA = b->team == sim::TeamName::A;
      const double cx = b->x + (isA ? -6.2 : 6.2);
      const double cy = b->y - 3.4;
      const double half = b->r * 1.24 * 0.5 + pad;
      if (base::abs(x - cx) < half && base::abs(y - cy) < half) return true;
    }
    return false;
  };
  const auto place = [&](base::Ref<AccessCover> cover) {
    const double radius = base::inexact::hypot(cover->width, cover->depth) / 2;
    if (sampleField(walk, cover->x, cover->y) > -radius - 0.15) return;
    if (!clearOfBeds(base::make<Point>({.x = cover->x, .y = cover->y}), radius,
                     map->cover.map([&](base::Ref<sim::MapCover> b) { return base::make<Bed>({{.x = b->x, .y = b->y}, b->w, b->h}); })))
      return;
    if (inBaseBay(cover->x, cover->y, radius + 0.5)) return;
    if (routes->sites.some(
            [&](base::Ref<StreetPlanSite> s) { return base::inexact::hypot(s->x - cover->x, s->y - cover->y) < s->radius + radius + .46; }))
      return;
    if (map->bases.some([&](base::Ref<sim::MapBase> b) {
          return b->spawns.some([&](base::Ref<sim::Point> s) { return base::inexact::hypot(s->x - cover->x, s->y - cover->y) < 1.55 + radius; });
        }))
      return;
    if (covers.some([&](base::Ref<AccessCover> c) { return base::inexact::hypot(c->x - cover->x, c->y - cover->y) < 2.3; })) return;
    covers.push(cover);
  };
  const auto gutter = [&](base::Ref<Run> run, double along, double across, double width) {
    const double c = base::inexact::cos(run->angle), s = base::inexact::sin(run->angle);
    place(base::make<AccessCover>({.kind = AccessCoverKind::grate,
                                   .x = run->x + c * along - s * across,
                                   .y = run->y + s * along + c * across,
                                   .angle = run->angle,
                                   .width = width,
                                   .depth = width * 0.39}));
  };
  for (const auto& lane : routes->lanes) {
    for (double along = 5 - base::mod(lane->station, 14); along < lane->length - 0.5; along += 14) {
      if (along < 0.5) continue;
      const double side = base::truthy(base::mod(base::floor((lane->station + along) / 14), 2)) ? 1 : -1;
      gutter(lane, along, side * (lane->radius - 1.7), 2.1);
    }
  }
  for (const auto& alley : routes->services) {
    if (alley->length > 6) gutter(alley, alley->length * 0.59, alley->radius - 1.42, 1.65);
    if (alley->length > 10) {
      const double c = base::inexact::cos(alley->angle), s = base::inexact::sin(alley->angle);
      const double along = alley->length * 0.28;
      place(base::make<AccessCover>({.kind = AccessCoverKind::manhole,
                                     .x = alley->x + c * along,
                                     .y = alley->y + s * along,
                                     .angle = alley->angle,
                                     .width = 1.05,
                                     .depth = 1.05}));
    }
  }
  // Architectural deck drainage grates cleanly OUTSIDE the teal arrival bay (which has its own built-in perimeter drains).
  for (const auto& base_ : map->bases) {
    const double dir = base_->team == sim::TeamName::A ? 1 : -1;
    const base::Array<std::tuple<double, double, double>> baseGrates{
        {base_->x + dir * 10.6, base_->y - 6.2, 0.0},
        {base_->x + dir * 10.6, base_->y + 6.2, 0.0},
        {base_->x + dir * 3.2, base_->y + 11.8, 0.0},
    };
    for (const auto& [gx, gy, ang] : baseGrates) {
      if (routes->shops.some([&](base::Ref<StreetPlanShops> s) { return base::inexact::hypot(s->x - gx, s->y - gy) < 3.4; })) continue;
      place(base::make<AccessCover>({.kind = AccessCoverKind::grate, .x = gx, .y = gy, .angle = ang, .width = 2.05, .depth = 0.78}));
    }
  }
  // Keep starting base plazas free of stray sewer manholes; place utility manholes along outer lane shoulders when no alleys exist.
  if (!covers.some([&](base::Ref<AccessCover> c) { return c->kind == AccessCoverKind::manhole; })) {
    for (const auto& lane : routes->lanes) {
      const double c = base::inexact::cos(lane->angle), s = base::inexact::sin(lane->angle);
      for (const auto& frac : base::Array<double>{0.22, 0.78}) {
        const double along = lane->length * frac;
        const double across = lane->radius - 2.35;
        place(base::make<AccessCover>({.kind = AccessCoverKind::manhole,
                                       .x = lane->x + c * along - s * across,
                                       .y = lane->y + s * along + c * across,
                                       .angle = lane->angle,
                                       .width = 1.05,
                                       .depth = 1.05}));
      }
    }
  }
  return covers;
}

}  // namespace cl::client
