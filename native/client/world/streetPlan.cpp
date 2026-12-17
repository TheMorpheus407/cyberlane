#include "client/world/streetPlan.h"

#include "base/inexact.h"
#include "client/world/framePort.h"
#include "client/world/yardSurfacePlan.h"

namespace cl::client {

base::Ref<StreetPlan> streetPlan(base::Ref<sim::MapData> map, base::Array<base::Ref<WorldPlacement>> placements) {
  const base::Array<base::Ref<LaneRun>> lanes{};
  for (const auto& lane : map->lanes) {
    const auto points = lane->waypoints;
    const auto start = points.get(0);
    if (!start) continue;
    const auto nearest = map->bases.slice(1).reduce(
        [&](base::Ref<sim::MapBase> a, base::Ref<sim::MapBase> b) {
          return base::inexact::hypot(b->x - start->x, b->y - start->y) < base::inexact::hypot(a->x - start->x, a->y - start->y) ? b : a;
        },
        map->bases[0]);
    const base::Array<base::Ref<LaneRun>> runs{};
    double station = 0;
    for (double i = 1; i < points.length(); i++) {
      const auto a = points[i - 1], b = points[i];
      const auto shape = map->walkable.find([&](sim::WalkShape s) {
        const auto sCapsule = s.tryAs<sim::CapsuleShape>();
        return sCapsule && sCapsule->tag == "lane" &&
               ((sCapsule->ax == a->x && sCapsule->ay == a->y && sCapsule->bx == b->x && sCapsule->by == b->y) ||
                (sCapsule->bx == a->x && sCapsule->by == a->y && sCapsule->ax == b->x && sCapsule->ay == b->y));
      });
      const double length = base::inexact::hypot(b->x - a->x, b->y - a->y);
      if (shape.has() && length > 0)
        runs.push(base::make<LaneRun>({
            {.x = a->x,
             .y = a->y,
             .angle = base::inexact::atan2(b->y - a->y, b->x - a->x),
             .length = length,
             .radius = CL_GET(*shape, r),
             .name = base::toUpperCase(lane->id)},
            station,
            0,
            nearest->team,
        }));
      station += length;
    }
    for (const auto& run : runs) {
      const auto copy = base::make<LaneRun>(*run);
      copy->middle = station / 2;
      lanes.push(copy);
    }
  }
  const base::Array<base::Ref<Run>> services{};
  for (const auto& s : map->walkable) {
    const auto sCapsule = s.tryAs<sim::CapsuleShape>();
    if (!sCapsule || sCapsule->tag == "lane") continue;
    services.push(base::make<Run>({.x = sCapsule->ax,
                                   .y = sCapsule->ay,
                                   .angle = base::inexact::atan2(sCapsule->by - sCapsule->ay, sCapsule->bx - sCapsule->ax),
                                   .length = base::inexact::hypot(sCapsule->bx - sCapsule->ax, sCapsule->by - sCapsule->ay),
                                   .radius = sCapsule->r,
                                   .name = sCapsule->tag == "trench" ? "DRAIN" : "SERVICE"}));
  }
  const auto sites = map->structures.map([&](base::Ref<sim::MapStructure> s) {
    return base::make<StreetPlanSite>({
        .x = s->x,
        .y = s->y,
        .radius = s->kind == sim::StructureKind::core   ? 5.17
                  : s->kind == sim::StructureKind::gate ? 2.48
                                                        : 2.12,
        .title = s->kind == sim::StructureKind::core   ? "FRAME PORT"
                 : s->kind == sim::StructureKind::gate ? "GATE"
                                                       : "DEFENSE NODE",
        .serial = s->kind == sim::StructureKind::core ? base::toUpperCase(map->name) : "HOLDFAST",
        .team = s->team,
    });
  });
  map->camps.forEach([&](base::Ref<sim::MapCamp> c, double i) {
    const auto court = serviceCourt(base::make<ServiceCourtSite>({.type = c->type, .id = c->id}));
    sites.push(base::make<StreetPlanSite>(
        {.x = c->x, .y = c->y, .radius = 3.35, .title = court ? court->title : "DEPOT", .serial = base::padStart(base::str(i + 1), 2, "0")}));
  });
  map->objectives.forEach([&](base::Ref<sim::MapObjective> o) {
    sites.push(base::make<StreetPlanSite>(
        {.x = o->x, .y = o->y, .radius = 4.1, .title = base::toUpperCase(o->type), .serial = o->type == "relay" ? "LONGWAVE" : "GRUNDMANN"}));
  });
  const auto shops = placements.filter([&](base::Ref<WorldPlacement> p) { return p->part == "shop_mark"; });
  const auto aprons = map->bases.filter([&](base::Ref<sim::MapBase> b) { return b->spawns.length() > 0; }).map([&](base::Ref<sim::MapBase> b) {
    const auto xs = b->spawns.map([&](base::Ref<sim::Point> p) { return p->x; });
    const auto ys = b->spawns.map([&](base::Ref<sim::Point> p) { return p->y; });
    const double x = base::min(xs) - 2.2, y = base::min(ys) - 1.6;
    const auto apron = base::make<Rect>({{.x = x, .y = y}, base::max(xs) + 2.2 - x, base::max(ys) + 1.6 - y});
    const auto framePort = portLabel(apron, b->spawns.map([&](base::Ref<sim::Point> p) { return base::make<Point>({.x = p->x, .y = p->y}); }),
                                     shops.map([&](base::Ref<WorldPlacement> p) { return base::make<Shop>({{.x = p->x, .y = p->y}, p->sx}); }));
    return base::make<Apron>({.x = apron->x,
                              .y = apron->y,
                              .width = apron->width,
                              .depth = apron->depth,
                              .team = b->team,
                              .framePort = base::make<ApronFramePort>({.x = framePort->x, .y = framePort->y}),
                              .spawns = b->spawns.map([&](base::Ref<sim::Point> p) { return base::make<ApronSpawns>({.x = p->x, .y = p->y}); })});
  });
  return base::make<StreetPlan>(
      {.width = map->width,
       .height = map->height,
       .cover = map->cover,
       .lanes = lanes,
       .services = services,
       .sites = sites,
       .shops = shops.map([&](base::Ref<WorldPlacement> p) { return base::make<StreetPlanShops>({.x = p->x, .y = p->y, .sx = p->sx}); }),
       .aprons = aprons});
}

/** Stationing along each lane keeps both approaches equal even on a curved street. */
Team approachAt(base::Ref<LaneRun> run, double along) {
  return run->station + along < run->middle ? run->startTeam : run->startTeam == Team::A ? Team::B : Team::A;
}

base::Opt<Team> laneEdgeAt(base::Array<base::Ref<LaneRun>> lanes, double x, double y) {
  double closest = 0.8;
  base::Opt<Team> team = base::none;
  for (const auto& run : lanes) {
    const double dx = x - run->x, dy = y - run->y;
    const double c = base::inexact::cos(run->angle), s = base::inexact::sin(run->angle);
    const double along = base::max(0, base::min(run->length, dx * c + dy * s));
    const double gap = base::abs(base::inexact::hypot(dx - along * c, dy - along * s) - run->radius);
    if (gap < closest) {
      closest = gap;
      team = approachAt(run, along);
    }
  }
  return team;
}

}  // namespace cl::client
