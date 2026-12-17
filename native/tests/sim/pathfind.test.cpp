#include "sim/world/pathfind.h"
#include "base/test.h"
#include "sim/content/data.h"
#include "sim/world/grid.h"
#include "tests/sim/helpers.h"

namespace cl::sim {

static base::Ref<Grid> tiny();
static void assertWalkable(base::Ref<Grid> g, double sx, double sy, base::Array<double> path);

static base::Ref<Grid> tiny() {
  return buildGrid(tinyMap(), {base::make<Footprint>({.x = 30, .y = 20, .r = 1.5})});
}

/** Every leg of the path must be a straight line over routable cells. */
static void assertWalkable(base::Ref<Grid> g, double sx, double sy, base::Array<double> path) {
  double px = sx;
  double py = sy;
  for (double i = 0; i < path.length(); i += 2) {
    test::ok(lineClear(g, g->nav, px, py, path[i], path[i + 1]), base::cat("leg ", i / 2, " from ", px, ",", py, " to ", path[i], ",", path[i + 1]));
    px = path[i];
    py = path[i + 1];
  }
}

CL_TEST("pathfind: a clear line needs no search and ends exactly at the goal") {
  const auto g = tiny();
  const auto path = findPath(g, createPathScratch(g), 36, 18, 44, 22);
  test::deepEqual(path, base::Array<double>{44, 22});
}

CL_TEST("pathfind: routes around a wall and is smoothed to a few corners") {
  const auto g = tiny();
  const auto path = findPath(g, createPathScratch(g), 40, 6, 40, 20);
  test::ok(path, "the alley is connected to the lane");
  assertWalkable(g, 40, 6, *path);
  test::deepEqual(path->slice(-2), base::Array<double>{40, 20});
  test::ok(path->length() / 2 <= 6, base::cat("expected a handful of corners, got ", path->length() / 2));
  const double length = pathLength(40, 6, *path);
  test::ok(length > 14 && length < 30, base::cat("detour length ", length));
}

CL_TEST("pathfind: passes a structure on the lane instead of walking through it") {
  const auto g = tiny();
  const auto path = findPath(g, createPathScratch(g), 24, 20, 36, 20);
  test::ok(path->length() >= 4, "needs at least one corner");
  assertWalkable(g, 24, 20, *path);
}

CL_TEST("pathfind: a goal inside a structure or wall is snapped to the near side") {
  const auto g = tiny();
  const auto fromLeft = findPath(g, createPathScratch(g), 22, 20, 30, 20);
  const auto fromRight = findPath(g, createPathScratch(g), 38, 20, 30, 20);
  test::ok((*fromLeft)[fromLeft->length() - 2] < 30);
  test::ok((*fromRight)[fromRight->length() - 2] > 30);
  const auto intoWall = findPath(g, createPathScratch(g), 40, 20, 40, 28);
  test::ok((*intoWall)[intoWall->length() - 1] < 26, "ends on the lane, not in the wall");
}

CL_TEST("pathfind: no route to a point far from any ground") {
  const auto g = tiny();
  test::equal(findPath(g, createPathScratch(g), 40, 20, 5, 38), base::none);
}

CL_TEST("pathfind: the same query gives the same path, whatever was searched before") {
  const auto g = tiny();
  const auto fresh = findPath(g, createPathScratch(g), 40, 6, 62, 22);
  const auto used = createPathScratch(g);
  findPath(g, used, 12, 20, 68, 20);
  findPath(g, used, 46, 6, 16, 22);
  test::deepEqual(findPath(g, used, 40, 6, 62, 22), fresh);
}

CL_TEST("pathfind: long routes across District are walkable") {
  const auto map = loadMap("district");
  const auto rules = loadBalance()->structures;
  const auto g = buildGrid(map, map->structures.map([&](base::Ref<MapStructure> s) {
    return base::make<Footprint>({.x = s->x, .y = s->y, .r = base::field<base::Ref<StructureData>>(rules, base::str(s->kind))->radius});
  }));
  const auto scratch = createPathScratch(g);
  const auto a = map->bases[0]->spawns[0];
  // The TypeScript lists a spawn, a camp, an objective and a waypoint as one array of things with x and y; here each
  // is given as the point it is used as.
  for (const auto& target : base::Array<base::Ref<Point>>{
           map->bases[1]->spawns[0],
           base::make<Point>({.x = map->camps[3]->x, .y = map->camps[3]->y}),
           base::make<Point>({.x = map->objectives[0]->x, .y = map->objectives[0]->y}),
           map->lanes[1]->waypoints[3],
       }) {
    const auto path = findPath(g, scratch, a->x, a->y, target->x, target->y);
    test::ok(path, base::cat("route to ", target->x, ",", target->y));
    assertWalkable(g, a->x, a->y, *path);
  }
}

}  // namespace cl::sim
