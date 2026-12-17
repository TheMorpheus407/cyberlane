// Neither team may gain from the order in which things are created or searched. The maps are mirror images left
// to right; these tests check that the rules treat mirrored situations as mirror images.
#include <string>
#include <tuple>

#include "base/test.h"
#include "sim/math/prng.h"
#include "sim/systems/movement.h"
#include "sim/types.h"
#include "sim/world/entity.h"
#include "sim/world/grid.h"
#include "tests/sim/helpers.h"

namespace cl::sim {

static base::Array<std::string> mirroredPositions(base::Ref<Scene> s, base::Array<base::Ref<Entity>> list);
static base::Array<std::string> positions(base::Array<base::Ref<Entity>> list);

static base::Array<std::string> mirroredPositions(base::Ref<Scene> s, base::Array<base::Ref<Entity>> list) {
  return list
      .map([&](base::Ref<Entity> e) { return base::cat(e->subtype, ":", base::toFixed(s->ctx->map->width - e->x, 6), ":", base::toFixed(e->y, 6)); })
      .sort();
}

static base::Array<std::string> positions(base::Array<base::Ref<Entity>> list) {
  return list.map([&](base::Ref<Entity> e) { return base::cat(e->subtype, ":", base::toFixed(e->x, 6), ":", base::toFixed(e->y, 6)); }).sort();
}

CL_TEST("symmetry: a route for team B is the exact mirror image of team A's route in the mirrored situation") {
  for (const auto& [mapId, teamSize] : base::Array<std::tuple<std::string, double>>{{"district", 4}, {"backstreet", 1}}) {
    const auto s = scene(base::make<SceneOptions>({.map = loadMap(mapId), .teamSize = teamSize}));
    const auto a = operative(s, 0);
    const auto b = operative(s, teamSize);
    const auto prng = createPrng(11);
    const double w = s->ctx->map->width;
    double compared = 0;
    for (double i = 0; i < 4000 && compared < 300; i++) {
      const double sx = prng->next() * w;
      const double sy = prng->next() * s->ctx->map->height;
      if (!isNav(s->ctx->grid, sx, sy)) continue;
      const double gx = prng->next() * w;
      const double gy = prng->next() * s->ctx->map->height;
      for (const auto& [e, x] : base::Array<std::tuple<base::Ref<Entity>, double>>{{a, sx}, {b, w - sx}}) {
        e->x = x;
        e->y = sy;
        e->path = base::Array<double>{};
        e->pathIdx = 0;
      }
      const bool foundA = setGoal(s->ctx, s->world, a, gx, gy);
      const bool foundB = setGoal(s->ctx, s->world, b, w - gx, gy);
      test::equal(foundA, foundB, base::cat(mapId, ": reachable for both or for neither"));
      if (!foundA) continue;
      compared++;
      test::equal(a->path.length(), b->path.length(), base::cat(mapId, ": same number of corners"));
      for (double k = 0; k < a->path.length(); k += 2) {
        test::ok(base::abs(w - a->path[k] - b->path[k]) < 1e-9 && a->path[k + 1] == b->path[k + 1], base::cat(mapId, ": corner ", k / 2));
      }
    }
    test::ok(compared >= 100, base::cat(mapId, ": compared ", compared, " routes"));
  }
}

CL_TEST("symmetry: waves spawn and march as mirror images, slot by slot") {
  const auto s = scene(base::make<SceneOptions>({.map = loadMap("backstreet"), .teamSize = 1, .waves = true}));
  run(s, 301);
  const auto drones = s->world->entities.filter([&](base::Ref<Entity> e) { return e->kind == EntityKind::drone; });
  const auto a = drones.filter([&](base::Ref<Entity> e) { return e->team == 0; });
  const auto b = drones.filter([&](base::Ref<Entity> e) { return e->team == 1; });
  test::deepEqual(positions(b), mirroredPositions(s, a), "at the spawn");
  // Slot by slot: the n-th Drone of one team mirrors the n-th Drone of the other.
  for (double i = 0; i < a.length(); i++) {
    test::ok(base::abs(s->ctx->map->width - a[i]->x - b[i]->x) < 1e-9 && base::abs(a[i]->y - b[i]->y) < 1e-9, base::cat("slot ", i));
  }
  run(s, 15 * 30);
  const auto a2 = s->world->entities.filter([&](base::Ref<Entity> e) { return e->kind == EntityKind::drone && e->team == 0; });
  const auto b2 = s->world->entities.filter([&](base::Ref<Entity> e) { return e->kind == EntityKind::drone && e->team == 1; });
  for (double i = 0; i < a2.length(); i++) {
    test::ok(base::abs(s->ctx->map->width - a2[i]->x - b2[i]->x) < 1e-6 && base::abs(a2[i]->y - b2[i]->y) < 1e-6, base::cat("after 15 s, slot ", i));
  }
}

CL_TEST("symmetry: camps on both halves are mirror images, member by member") {
  const auto s = scene(base::make<SceneOptions>({.map = loadMap("district"), .teamSize = 4}));
  const auto camps = s->ctx->map->camps;
  for (double i = 0; i < camps.length(); i++) {
    if (camps[i]->side != TeamName::A) continue;
    const double twin = camps.findIndex([&](base::Ref<MapCamp> c) {
      return c->side == TeamName::B && c->type == camps[i]->type && c->y == camps[i]->y && base::abs(c->x - (240 - camps[i]->x)) < 1e-9;
    });
    test::ok(twin >= 0, base::cat(camps[i]->id, " has a mirror camp"));
    const auto mine = s->world->camps[i]->members.map([&](double id) { return *getEntity(s->world, id); });
    const auto theirs = s->world->camps[twin]->members.map([&](double id) { return *getEntity(s->world, id); });
    for (double m = 0; m < mine.length(); m++) {
      test::ok(base::abs(240 - mine[m]->x - theirs[m]->x) < 1e-9 && mine[m]->y == theirs[m]->y, base::cat(camps[i]->id, " member ", m));
    }
  }
}

}  // namespace cl::sim
