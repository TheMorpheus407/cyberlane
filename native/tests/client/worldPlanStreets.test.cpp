#include "base/base.h"
#include "base/host.h"
#include "base/inexact.h"
#include "base/test.h"
#include "client/world/cityPlan.h"
#include "client/world/fields.h"
#include "client/world/framePort.h"
#include "client/world/placements.h"
#include "client/world/streetPlan.h"
#include "client/world/worldPlan.h"
#include "sim/content/data.h"

namespace cl::client {

static base::Json backstreet() {
  static thread_local const auto value = base::readJsonFile(base::contentPath("maps/backstreet.json"));
  return value;
}

static base::Json district() {
  static thread_local const auto value = base::readJsonFile(base::contentPath("maps/district.json"));
  return value;
}

static base::Json kitTable() {
  static thread_local const auto value = base::readJsonFile(base::repoPath("art/world/world_table.json"));
  return value;
}

static base::Record<base::Ref<KitDims>> kit() {
  static thread_local const auto value = [] {
    base::Record<base::Ref<KitDims>> result;
    for (const auto& [name, dims] : kitTable().asObject().entries()) {
      if (name != "_doc") result.set(name, base::castJson<base::Ref<KitDims>>(dims));
    }
    return result;
  }();
  return value;
}

CL_TEST("Backstreet keeps the Team A re-entry title on its apron clear of the Credence field") {
  const auto map = base::castJson<base::Ref<sim::MapData>>(backstreet());
  const auto streets = streetPlan(map, planWorld(map, base::make<PlanOptions>({.kit = kit()}))->placements);
  const auto apron = streets->aprons.find([&](base::Ref<Apron> a) { return a->team == Team::A; });
  const auto shop = streets->shops.get(0);
  test::ok(apron && shop);
  const double titleSize = 0.58;
  const double fieldBottom = shop->y + 2.95 * shop->sx;
  const double titleTop = apron->framePort->y - titleSize;
  test::ok(titleTop > fieldBottom);
  test::ok(titleTop > apron->y && apron->framePort->y < apron->y + apron->depth);
  test::ok(apron->framePort->x > apron->x && apron->framePort->x < apron->x + apron->width);
}

CL_TESTS() {
  for (const auto& data : base::Array<base::Json>{district(), backstreet()}) {
    const auto map = base::castJson<base::Ref<sim::MapData>>(data);
    test::add(map->name + " assigns both approach colours by distance along each lane", [=] {
      const auto plan = planWorld(map, base::make<PlanOptions>({.kit = kit()}));
      const auto streets = streetPlan(map, plan->placements);
      test::equal(streets->sites.length(), map->structures.length() + map->camps.length() + map->objectives.length());
      test::equal(streets->aprons.length(), map->bases.length());
      test::equal(streets->shops.length(), 2);
      for (const auto& apron : streets->aprons) {
        const double left = apron->framePort->x, top = apron->framePort->y - 0.47;
        const double right = left + PORT_TEXT()->width, bottom = top + PORT_TEXT()->depth;
        for (const auto& seat : apron->spawns) {
          test::ok(right < seat->x - 1.54 || left > seat->x + 1.54 || bottom < seat->y - 1.54 || top > seat->y + 1.54,
                   base::cat(map->id, " berth touches the ", base::str(apron->team), " title"));
        }
        for (const auto& shop : streets->shops) {
          test::ok(right < shop->x - 2.8 * shop->sx || left > shop->x + 2.8 * shop->sx || bottom < shop->y - 2.1 * shop->sx ||
                       top > shop->y + 2.95 * shop->sx,
                   base::cat(map->id, " exchange touches the ", base::str(apron->team), " title"));
        }
      }
      for (const auto& lane : map->lanes) {
        const auto runs = streets->lanes.filter([&](base::Ref<LaneRun> r) { return r->name == base::toUpperCase(lane->id); });
        test::equal(runs.length(), lane->waypoints.length() - 1);
        double distance = 0;
        for (const auto& r : runs) {
          test::equal(r->station, distance);
          for (const auto& t : base::Array<double>{0.23, 0.77}) {
            const double along = r->length * t;
            const double x = r->x + along * base::inexact::cos(r->angle) - r->radius * base::inexact::sin(r->angle);
            const double y = r->y + along * base::inexact::sin(r->angle) + r->radius * base::inexact::cos(r->angle);
            test::equal(laneEdgeAt(streets->lanes, x, y), approachAt(r, along));
          }
          distance += r->length;
        }
        test::equal(runs[0]->middle, distance / 2);
        test::equal(approachAt(runs[0], 0), Team::A);
        test::equal(approachAt(runs[runs.length() - 1], runs[runs.length() - 1]->length), Team::B);
      }
      test::equal(laneEdgeAt(streets->lanes, -20, -20), base::none);
    });

    test::add(map->name + " keeps every building and its camera-side projection clear of play", [=] {
      const auto plan = planWorld(map, base::make<PlanOptions>({.kit = kit()}));
      const auto buildings = cityPlan(map, plan, kit());
      test::deepEqual(buildings, cityPlan(map, plan, kit()));
      test::ok(buildings.some([&](base::Ref<Building> b) { return b->bottom == ROOF_Y; }));
      test::ok(buildings.some([&](base::Ref<Building> b) { return b->bottom < 0; }));
      for (const auto& b : buildings) {
        // A one-metre allowance covers the roof housing on the main building.
        const double top = base::max(0, b->bottom + b->height + 1);
        const double left = base::max(0, b->x - b->width / 2 - 0.45 * top);
        const double right = base::min(map->width, b->x + b->width / 2 + 0.45 * top);
        const double north = base::max(0, b->y - b->depth / 2 - top * 1.2);
        const double south = base::min(map->height, b->y + b->depth / 2);
        for (double y = north; y <= south; y += 0.5) {
          for (double x = left; x <= right; x += 0.5) {
            test::ok(exactDistance(map, x, y) > 0, base::cat("building projects onto open ground at ", x, ",", y));
          }
        }
      }
    });
  }
}

}  // namespace cl::client
