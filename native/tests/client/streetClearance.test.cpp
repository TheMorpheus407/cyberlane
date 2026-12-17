#include "client/world/streetClearance.h"
#include "base/inexact.h"
#include "base/test.h"
#include "client/world/placements.h"

namespace cl::client {

static base::Ref<Footprint> box(double x, double y, double width, double depth, double yaw = 0);
static base::Ref<KitDims> dims(double w, double h, double d);
static base::Record<base::Ref<KitDims>> kit();
static base::Ref<WorldPlacement> lamp(double x, double y);

static base::Ref<Footprint> box(double x, double y, double width, double depth, double yaw) {
  return base::make<Footprint>({.x = x, .y = y, .width = width, .depth = depth, .yaw = yaw});
}

static base::Ref<KitDims> dims(double w, double h, double d) {
  return base::make<KitDims>({.dims = {w, h, d}, .bbox_min = {-w / 2, 0, -d / 2}, .bbox_max = {w / 2, h, d / 2}});
}

static base::Record<base::Ref<KitDims>> kit() {
  static thread_local const base::Record<base::Ref<KitDims>> value{
      {"street_lamp_neon", dims(0.6, 2.2, 0.6)}, {"vending_glow", dims(1, 2, 0.8)}, {"sign_bao", dims(2, 1, 0.2)}, {"base_shop_bay", dims(5, 3, 2)}};
  return value;
}

static base::Ref<WorldPlacement> lamp(double x, double y) {
  return place("street_lamp_neon", Layer::scenery, x, y, 0, base::make<PlaceOpts>({.elev = 0.9, .sx = 1, .sy = 1, .sz = 1, .solid = true}));
}

CL_TEST("two footprints reach into each other by their smallest overlap, also when one is turned") {
  test::equal(penetration(box(0, 0, 2, 2), box(3, 0, 2, 2)), 0);
  test::ok(base::abs(penetration(box(0, 0, 2, 2), box(1.5, 0, 2, 2)) - 0.5) < 1e-9);
  // A square turned by an eighth reaches further along the axes of the other.
  test::ok(penetration(box(0, 0, 2, 2), box(2.2, 0, 2, 2, base::inexact::PI / 4)) > 0.2);
  test::equal(penetration(box(0, 0, 2, 2), box(2.5, 0, 2, 2, base::inexact::PI / 4)), 0);
}

CL_TEST("a lamp inside a house front steps aside by the shortest way that is free") {
  const auto house = box(0, 0, 4, 4);
  const auto moved = clearStreetPieces({lamp(0, 2.1)}, kit(), {house}, [&](base::Ref<WorldPlacement>, bool) { return true; })[0];
  test::equal(penetration(base::make<Footprint>({.x = moved->x, .y = moved->y, .width = 0.6, .depth = 0.6, .yaw = 0}), house) <= 0.1, true);
  test::ok(base::inexact::hypot(moved->x, moved->y - 2.1) <= 0.4 + 1e-9);
}

CL_TEST("a piece with nowhere to stand is left out; what stands free keeps its place") {
  const auto house = box(0, 0, 4, 4);
  const base::Array<base::Ref<WorldPlacement>> pieces{lamp(0, 2.1), lamp(8, 0)};
  const auto kept = clearStreetPieces(pieces, kit(), {house}, [&](base::Ref<WorldPlacement>, bool moved) { return !moved; });
  test::deepEqual(kept, base::Array<base::Ref<WorldPlacement>>{pieces[1]});
}

CL_TEST("two lamps in one spot become one lamp and its neighbour; signs and shop bays never move") {
  const auto bay = place("base_shop_bay", Layer::scenery, 20, 0, 0, base::make<PlaceOpts>({.elev = 0.9, .sx = 1, .sy = 1, .sz = 1, .solid = true}));
  const auto sign = place("sign_bao", Layer::scenery, 20, 1, 0, base::make<PlaceOpts>({.elev = 2, .sx = 1, .sy = 1, .sz = 1, .solid = true}));
  const auto out =
      clearStreetPieces({lamp(0, 0), lamp(0.1, 0), bay, sign, lamp(20, 0.5)}, kit(), {}, [&](base::Ref<WorldPlacement>, bool) { return true; });
  test::equal(out.length(), 5);
  test::deepEqual(out[0], lamp(0, 0));
  test::ok(base::inexact::hypot(out[1]->x - out[0]->x, out[1]->y - out[0]->y) >= 0.5 - 1e-9);
  test::deepEqual(base::Array<base::Ref<WorldPlacement>>{out[2], out[3]}, base::Array<base::Ref<WorldPlacement>>{bay, sign});
  // The lamp that stood in the shop bay stands outside it now.
  test::ok(base::abs(out[4]->y) > 1.2 || base::abs(out[4]->x - 20) > 2.7);
}

}  // namespace cl::client
