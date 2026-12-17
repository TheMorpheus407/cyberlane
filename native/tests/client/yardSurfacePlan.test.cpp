#include "client/world/yardSurfacePlan.h"
#include "base/test.h"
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

CL_TEST("each service court samples its own flush floor under the live camp or objective") {
  const auto map = base::fromJson<base::Ref<sim::MapData>>(district());
  const auto plan = yardSurfacePlan(map);
  test::ok(plan);
  const auto all =
      map->camps.map([](base::Ref<sim::MapCamp> c) { return base::make<sim::MapObjective>({.id = c->id, .type = c->type, .x = c->x, .y = c->y}); })
          .concat(map->objectives);
  test::equal(plan->regions.length(), all.length());
  for (const auto& c : all) {
    const double i = plan->lookup[base::floor(c->y) * map->width + base::floor(c->x)] - 1;
    const auto region = plan->regions.get(i);
    test::equal(region ? base::Opt<double>(region->x) : base::none, c->x);
    test::equal(region ? base::Opt<double>(region->z) : base::none, c->y);
    const auto court = serviceCourt(base::make<ServiceCourtSite>({.type = c->type, .id = c->id}));
    test::equal(region ? base::Opt<double>(region->stock) : base::none, court ? base::Opt<double>(court->tile) : base::none);
  }
  test::equal(base::Set<double>::from(plan->regions.map([](auto s) { return s->stock; })).size(), 8);
  test::equal(plan->lookup[0], 0);
  test::equal(yardSurfacePlan(base::fromJson<base::Ref<sim::MapData>>(backstreet())), base::none);
}

}  // namespace cl::client
