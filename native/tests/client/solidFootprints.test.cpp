#include <string>

#include "base/host.h"
#include "base/inexact.h"
#include "base/test.h"
#include "client/world/buildings/layout.h"
#include "client/world/buildings/lowerCity.h"
#include "client/world/placements.h"
#include "client/world/shopPlan.h"
#include "client/world/solidFootprints.h"
#include "client/world/solidSurvey.h"
#include "client/world/worldPlan.h"
#include "sim/content/data.h"

namespace cl::client {

static base::Json district() {
  static thread_local const auto value = base::readJsonFile(base::contentPath("maps/district.json"));
  return value;
}

static base::Json backstreet() {
  static thread_local const auto value = base::readJsonFile(base::contentPath("maps/backstreet.json"));
  return value;
}

static base::Json table() {
  static thread_local const auto value = base::readJsonFile(base::repoPath("art/world/world_table.json"));
  return value;
}

static base::Record<base::Ref<KitDims>> kit() {
  static thread_local const auto value = [] {
    base::Record<base::Ref<KitDims>> result;
    for (const auto& [k, dims] : table().asObject().entries()) {
      if (k != "_doc") result.set(k, base::castJson<base::Ref<KitDims>>(dims));
    }
    return result;
  }();
  return value;
}

namespace {
// The source hands occupiedCells an object with one key more than a Volume has (`bottom: 3.47`), which TypeScript's
// structural typing lets through; here that object is a record of its own that is a Volume.
struct ElevatedVolume : Volume {
  double bottom;
};
CL_FIELDS_EXTENDS(ElevatedVolume, Volume, bottom);
}  // namespace

CL_TEST("a thin corner entering a core cell counts, including on an elevated or rotated object") {
  const auto open = base::Uint8Array::from(base::Array<double>{0, 0, 0, 1});
  const auto grid = base::make<SceneryGrid>({.cell = .5, .cols = 2, .rows = 2, .open = open, .nav = open});
  const auto v = base::make<ElevatedVolume>({{.x = .4, .y = .52, .width = .2, .depth = .05, .yaw = 0}, 3.47});
  test::deepEqual(occupiedCells(grid, v), base::Array<double>{});
  const auto shifted = base::make<ElevatedVolume>(*v);
  shifted->x = .401;
  test::deepEqual(occupiedCells(grid, shifted), base::Array<double>{3});
  const auto rotated = base::make<ElevatedVolume>(*v);
  rotated->x = .44;
  rotated->y = .59;
  rotated->yaw = base::inexact::PI / 4;
  test::deepEqual(occupiedCells(grid, rotated), base::Array<double>{3});
  test::equal(fitSolid(grid, rotated, 0), base::none);
  const auto fitted = fitSolid(grid, rotated, 1);
  test::ok(fitted);
  test::deepEqual(occupiedCells(grid, *fitted), base::Array<double>{});
  test::equal((*fitted)->yaw, rotated->yaw);
}

CL_TEST("off-centre kit pivots rotate the entire measured footprint") {
  const auto dims = base::make<KitDims>({.dims = {2, 1, 4}, .bbox_min = {0, 0, 0}, .bbox_max = {2, 1, 4}});
  const auto volume = kitVolume(base::make<WorldPlacement>({.part = "test",
                                                            .layer = Layer::base_,
                                                            .x = 10,
                                                            .y = 10,
                                                            .elev = 1,
                                                            .yaw = base::inexact::PI / 2,
                                                            .sx = 2,
                                                            .sy = 3,
                                                            .sz = 1,
                                                            .solid = false}),
                                dims);
  test::deepEqual(base::Array<double>{volume->x, volume->y, volume->width, volume->depth, volume->height}, base::Array<double>{12, 8, 4, 4, 4});
}

CL_TESTS() {
  for (const auto& raw : base::Array<base::Json>{district(), backstreet()}) {
    test::add(raw["name"].asString() + " has no standing scenery intersecting the core's walkable area", [=] {
      const auto map = base::castJson<base::Ref<sim::MapData>>(raw);
      const auto plan = planWorld(map, base::make<PlanOptions>({.kit = kit()}));
      const auto grid = sceneryGrid(map);
      const auto places = buildingPlaces(map, plan, kit(), shopPlan(map, plan, kit()));
      test::deepEqual(surveySolids(grid, plan, kit(), places,
                                   lowerCityPlaces(base::make<LowerCityPlacesMap>({.width = map->width, .height = map->height}), places), map)
                          ->crossings,
                      base::Array<base::Ref<Crossing>>{});
      for (const auto& kind : base::Array<std::string>{"credence", "kestrel", "longwave", "bao", "vehicle", "planter", "bench", "tenement",
                                                       "courtyard", "corner-house", "substation", "kiosk"}) {
        test::ok(places.some([&](base::Ref<BuildingPlace> p) { return base::str(p->kind) == kind; }), kind);
      }
      for (const auto& base_ : map->bases) {
        const auto oldHall = base::make<Volume>({.x = base_->x, .y = base_->y - 7.55, .width = 9.65, .depth = 1.9, .yaw = .1});
        test::ok(occupiedCells(grid, oldHall).length() > 20, "old arrivals hall can be walked through");
        test::ok(places.some([&](base::Ref<BuildingPlace> p) {
          return p->kind == BuildingKind::credence && p->y < base_->y && base::inexact::hypot(p->x - base_->x, p->y - base_->y) < base_->r + 10;
        }));
      }
    });
  }
}

}  // namespace cl::client
