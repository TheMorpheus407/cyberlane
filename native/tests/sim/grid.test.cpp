#include "sim/world/grid.h"
#include "base/test.h"
#include "tests/sim/helpers.h"

namespace cl::sim {

CL_TEST("grid: 0.5 m cells from the map's walkable shapes") {
  const auto g = buildGrid(tinyMap(), {});
  test::equal(g->cell, 0.5);
  test::equal(g->cols, 160);
  test::equal(g->rows, 80);
  test::ok(isOpen(g, 40, 20), "lane centre is ground");
  test::ok(isOpen(g, 40, 6), "alley is ground");
  test::ok(!isOpen(g, 40, 11), "between alley and lane is wall");
  test::ok(!isOpen(g, 40, 38), "outside the lane is wall");
  test::ok(!isOpen(g, -1, 20) && cellAt(g, 200, 20) == -1, "outside the map");
}

CL_TEST("grid: structures block bodies but not line of sight; routing keeps one cell of clearance") {
  const auto g = buildGrid(tinyMap(), {base::make<Footprint>({.x = 30, .y = 20, .r = 1.5})});
  const double c = cellAt(g, 30.2, 20.2);
  test::equal(g->open[c], 1, "sight passes over a structure");
  test::equal(g->free[c], 0, "bodies do not");
  test::ok(!isNav(g, 31.8, 20.2), "the cell next to a structure is not routable");
  test::ok(isNav(g, 33, 20.2));
  test::ok(!isNav(g, 40, 14.2), "the cell next to a wall is not routable");
  test::ok(isNav(g, 40, 15.2));
}

CL_TEST("grid: cover patches are marked on the cells they contain") {
  const auto g = buildGrid(tinyMap(), {});
  test::equal(coverAt(g, 40, 24), 0);
  test::equal(coverAt(g, 37.2, 22.7), 0);
  test::equal(coverAt(g, 40, 21), -1);
  test::equal(coverAt(g, 44, 24), -1);
}

CL_TEST("grid: lineClear follows the cells of a segment") {
  const auto g = buildGrid(tinyMap(), {});
  test::ok(lineClear(g, g->open, 20, 20, 60, 20), "along the lane");
  test::ok(!lineClear(g, g->open, 40, 6, 40, 20), "through the wall between alley and lane");
  test::ok(lineClear(g, g->open, 34, 6, 34, 20), "down the connector");
  test::ok(lineClear(g, g->open, 40, 20, 40, 20), "a point");
  test::ok(!lineClear(g, g->open, 40, 20, 40, 39), "into the wall");
  test::equal(lineClear(g, g->open, 20, 18, 60, 22), lineClear(g, g->open, 60, 22, 20, 18), "symmetric here");
}

CL_TEST("grid: nearestNavCell snaps towards the reference point") {
  const auto g = buildGrid(tinyMap(), {base::make<Footprint>({.x = 30, .y = 20, .r = 1.5})});
  const double left = nearestNavCell(g, 30, 20, 10, 20, 16);
  const double right = nearestNavCell(g, 30, 20, 60, 20, 16);
  test::ok(left >= 0 && right >= 0);
  test::ok(base::mod(left, g->cols) * g->cell < 30, "approached from the left, the cell lies left of the structure");
  test::ok(base::mod(right, g->cols) * g->cell > 30, "approached from the right, right of it");
  test::equal(nearestNavCell(g, 40, 39, 40, 20, 2), -1, "nothing within two cells of a point deep in the wall");
}

CL_TEST("grid: both shipped maps are one connected region and contain every key point") {
  for (const auto& id : base::Array<std::string>{"district", "backstreet"}) {
    const auto map = loadMap(id);
    const auto rules = loadBalance()->structures;
    const auto g = buildGrid(map, map->structures.map([&](base::Ref<MapStructure> s) {
      return base::make<Footprint>({.x = s->x, .y = s->y, .r = base::toJson(rules)[base::str(s->kind)]["radius"].asNumber()});
    }));
    test::equal(g->regionCount, 1, base::cat(id, ": all routable ground is connected"));
    for (const auto& b : map->bases) {
      for (const auto& p : b->spawns) test::ok(isNav(g, p->x, p->y), base::cat(id, ": spawn ", p->x, ",", p->y));
    }
    for (const auto& c : map->camps) test::ok(isNav(g, c->x, c->y), base::cat(id, ": camp ", c->id));
    for (const auto& o : map->objectives) test::ok(isOpen(g, o->x, o->y), base::cat(id, ": objective ", o->id));
    for (const auto& l : map->lanes) {
      for (const auto& p : l->waypoints) test::ok(isOpen(g, p->x, p->y), base::cat(id, ": lane ", l->id));
    }
    for (const auto& s : map->structures) test::ok(isOpen(g, s->x, s->y), base::cat(id, ": structure ", s->id));
    for (const auto& c : map->cover) {
      test::ok(coverAt(g, c->x, c->y) == c->id || !isOpen(g, c->x, c->y), base::cat(id, ": cover ", c->id));
    }
  }
}

CL_TEST("grid: District measures 240 m by 150 m and is mirrored left to right") {
  const auto map = loadMap("district");
  test::equal(map->width, 240);
  test::equal(map->height, 150);
  const auto g = buildGrid(map, {});
  double mismatches = 0;
  for (double cy = 0; cy < g->rows; cy++) {
    for (double cx = 0; cx < g->cols / 2; cx++) {
      if (g->open[cy * g->cols + cx] != g->open[cy * g->cols + (g->cols - 1 - cx)]) mismatches++;
    }
  }
  test::ok(mismatches <= 20, base::cat("at most a few boundary cells differ between the halves, got ", mismatches));
}

CL_TEST("context: Drone routes of both teams are mirror images") {
  const auto s = scene(base::make<SceneOptions>({.map = loadMap("district"), .teamSize = 4}));
  for (double lane = 0; lane < s->ctx->laneIds.length(); lane++) {
    const auto a = s->ctx->routes[0][lane];
    const auto b = s->ctx->routes[1][lane];
    test::equal(a.length(), b.length());
    for (double i = 0; i < a.length(); i += 2) {
      test::equal(b[i], s->ctx->map->width - a[i]);
      test::equal(b[i + 1], a[i + 1]);
    }
  }
}

}  // namespace cl::sim
