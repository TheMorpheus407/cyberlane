#include "client/world/overlook.h"
#include "base/test.h"
#include "client/world/fields.h"
#include "sim/content/data.h"

namespace cl::client {

static base::Ref<sim::MapData> load(std::string id);

static base::Ref<sim::MapData> load(std::string id) {
  return base::fromJson<base::Ref<sim::MapData>>(base::readJsonFile(base::contentPath(base::cat("maps/", id, ".json"))));
}

CL_TEST("District opens over the lower promenade behind the bottom lane's south balustrade, Backstreet nowhere") {
  const auto backstreet = load("backstreet");
  test::equal(southOverlook(base::make<SouthOverlookMap>({.id = backstreet->id, .walkable = backstreet->walkable})), base::none);
  const auto map = load("district");
  const auto o = southOverlook(base::make<SouthOverlookMap>({.id = map->id, .walkable = map->walkable}));
  test::ok(o);
  const auto walk = walkField(map);
  for (double x = o->west + 0.5; x < o->east; x += 0.5) {
    const double north = overlookNorth(*o, x);
    // The opening begins behind the curb's wall, never on ground a unit can stand on, and not far behind it.
    test::ok(sampleField(walk, x, north) > 0.4, base::cat("walkable ground in the opening at x ", x));
    test::ok(sampleField(walk, x, north) < 1.0, base::cat("the opening starts far behind the curb at x ", x));
    test::ok(inOverlook(o, x, north + 0.01) && !inOverlook(o, x, north - 0.01));
  }
  test::ok(!inOverlook(o, o->west - 0.1, map->height - 1) && !inOverlook(o, o->east + 0.1, map->height - 1));
}

CL_TEST("a box reaches into the opening if any part of it does") {
  const auto map = load("district");
  const auto o = southOverlook(base::make<SouthOverlookMap>({.id = map->id, .walkable = map->walkable}));
  test::ok(o);
  const double north = overlookNorth(*o, o->apexX);
  test::ok(boxInOverlook(o, base::make<BoxInOverlookBox>({.left = o->apexX - 2, .right = o->apexX + 2, .top = north - 4, .bottom = north + 0.1})));
  test::ok(!boxInOverlook(o, base::make<BoxInOverlookBox>({.left = o->apexX - 2, .right = o->apexX + 2, .top = north - 4, .bottom = north - 1.5})));
  // West of the apex the edge lies further north: the box's west end is the one that reaches in.
  test::ok(boxInOverlook(
      o, base::make<BoxInOverlookBox>({.left = o->west + 1, .right = o->west + 9, .top = 120, .bottom = overlookNorth(*o, o->west + 1) + 0.1})));
  test::ok(!boxInOverlook(o, base::make<BoxInOverlookBox>({.left = o->west - 9, .right = o->west - 0.1, .top = 120, .bottom = 149})));
}

}  // namespace cl::client
