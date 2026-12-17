#include <tuple>

#include "base/inexact.h"
#include "base/test.h"
#include "sim/programs/blocking.h"
#include "sim/programs/scaling.h"
#include "sim/programs/uptime.h"
#include "sim/systems/hashState.h"
#include "sim/world/entity.h"
#include "sim/world/grid.h"
#include "tests/sim/helpers.h"

namespace cl::sim {

CL_TEST("world: entities are created in a fixed order and ids follow it") {
  const auto s = scene();
  const auto kinds = s->world->entities.map([&](base::Ref<Entity> e) { return e->kind; });
  test::deepEqual(kinds.slice(0, 6), base::Array<EntityKind>::filled(6, EntityKind::structure));
  test::deepEqual(kinds.slice(6, 10), base::Array<EntityKind>::filled(4, EntityKind::operative));
  test::deepEqual(kinds.slice(10), base::Array<EntityKind>{EntityKind::neutral, EntityKind::neutral});
  s->world->entities.forEach([&](base::Ref<Entity> e, double i) {
    test::equal(e->id, i + 1);
    test::equal(*getEntity(s->world, e->id), e);
  });
}

CL_TEST("world: seats, teams, spawn points and starting values") {
  const auto s = scene();
  test::deepEqual(s->world->players.map([&](base::Ref<Player> p) { return p->team; }), base::Array<double>{0, 0, 1, 1});
  test::deepEqual(s->world->players.map([&](base::Ref<Player> p) { return p->slot; }), base::Array<double>{0, 1, 0, 1});
  for (const auto& p : s->world->players) {
    const auto e = operative(s, p->seat);
    const auto spawn = s->ctx->bases[p->team]->spawns[p->slot];
    test::deepEqual(base::Array<double>{e->x, e->y}, base::Array<double>{spawn->x, spawn->y});
    test::equal(p->credits, 1100);
    test::equal(e->hp, 600);
    test::equal(e->maxHp, 600);
    test::equal(e->radius, 0.5);
    test::equal(e->atkDamage, 50);
    test::equal(e->atkRange, 6);
    test::equal(e->vision, 14);
    test::equal(e->plating, 20);
    test::equal(e->firewall, 20);
    test::equal(e->seat, p->seat);
    test::equal(e->alive, true);
  }
}

CL_TEST("world: what exists at the start is known to both teams under the same handles") {
  const auto s = scene();
  for (const auto& e : s->world->entities) {
    test::ok(e->alias[0] > 0);
    test::equal(e->alias[0], e->alias[1]);
    test::equal(*s->world->teams[0]->entityOfAlias.get(e->alias[0]), e->id);
    test::equal(*s->world->teams[1]->entityOfAlias.get(e->alias[1]), e->id);
  }
}

CL_TEST("world: District has two Gates per team, six camps per half and both objectives") {
  const auto s = scene(base::make<SceneOptions>({.map = loadMap("district"), .teamSize = 4}));
  const auto gates = s->world->structures.filter([&](base::Ref<Entity> e) { return e->subtype == "gate"; });
  test::equal(gates.filter([&](base::Ref<Entity> e) { return e->team == 0; }).length(), 2);
  test::equal(gates.filter([&](base::Ref<Entity> e) { return e->team == 1; }).length(), 2);
  test::equal(s->world->camps.length(), 12);
  const auto objectives =
      s->world->entities.filter([&](base::Ref<Entity> e) { return e->kind == EntityKind::neutral && e->campId < 0; }).map([&](base::Ref<Entity> e) {
        return e->subtype;
      });
  test::deepEqual(objectives.sort(), base::Array<std::string>{"relay", "wrecker"});
  test::deepEqual(base::Array<bool>{s->world->relay->entityId > 0, s->world->wrecker->entityId > 0}, base::Array<bool>{true, true});
  test::equal(s->world->players.length(), 8);
}

CL_TEST("world: the hash changes with the state and only with the state") {
  const auto a = scene();
  const auto b = scene();
  test::equal(hashWorld(a->world), hashWorld(b->world));
  run(a, 30);
  run(b, 30);
  test::equal(hashWorld(a->world), hashWorld(b->world));
  operative(b, 0)->hp -= 1e-9;
  test::notEqual(hashWorld(a->world), hashWorld(b->world), "a difference in the last bits of one number shows");
}

CL_TEST("movement: an Operative walks to its goal at its move speed") {
  const auto s = scene();
  const auto e = operative(s, 0);
  place(s, e, 20, 24);
  send(s, 0, base::make<CommandMove>({.x = 40, .y = 24}));
  run(s, 3);
  test::deepEqual(base::Array<double>{e->x, e->y}, base::Array<double>{20, 24}, "nothing happens before the window boundary");
  run(s, 60);
  test::ok(base::abs(e->x - 30) < 0.5, base::cat("after two seconds about 10 m are covered, got ", e->x - 20));
  run(s, 90);
  test::deepEqual(base::Array<double>{e->x, e->y}, base::Array<double>{40, 24});
  test::equal(e->order, 0, "the order ends on arrival");
}

CL_TEST("movement: bodies never end up inside walls or structures") {
  const auto s = scene();
  const auto e = operative(s, 0);
  place(s, e, 36, 18);
  const base::Array<std::tuple<double, double>> goals = {
      {40, 39}, {30, 20}, {40, 0}, {79, 20}, {40, 11},
  };
  for (const auto& [x, y] : goals) {
    send(s, 0, base::make<CommandMove>({.x = x, .y = y}));
    for (double i = 0; i < 150; i++) {
      run(s, 1);
      test::ok(isOpen(s->ctx->grid, e->x, e->y), base::cat("centre on ground at ", e->x, ",", e->y));
      for (const auto& [ox, oy] : base::Array<std::tuple<double, double>>{{0.45, 0}, {-0.45, 0}, {0, 0.45}, {0, -0.45}}) {
        const double c = base::floor((e->y + oy) / 0.5) * s->ctx->grid->cols + base::floor((e->x + ox) / 0.5);
        test::equal(s->ctx->grid->free[c], 1, base::cat("body clear of walls at ", e->x, ",", e->y));
      }
    }
  }
}

CL_TEST("movement: a unit pushed into a wall is pushed back out") {
  const auto s = scene();
  const auto e = operative(s, 0);
  place(s, e, 40, 14.1);
  run(s, 1);
  test::ok(e->y >= 14.49, base::cat("pushed out to ", e->y));
}

CL_TEST("movement: units that overlap are separated") {
  const auto s = scene();
  const auto a = operative(s, 0);
  const auto b = operative(s, 2);
  place(s, a, 40, 20);
  place(s, b, 40, 20);
  run(s, 20);
  const double d = base::sqrt(base::inexact::pow(a->x - b->x, 2) + base::inexact::pow(a->y - b->y, 2));
  test::ok(d >= 0.95, base::cat("distance ", d, " for two radii of 0.5"));
  test::ok(a->x < b->x, "from the same spot the lower id goes left");
}

CL_TEST("movement: allies arriving at the same point separate across their facing") {
  const auto s = scene();
  const auto a = operative(s, 0);
  const auto b = operative(s, 1);
  place(s, a, 40, 20);
  place(s, b, 40, 20);
  run(s, 1);
  test::equal(a->x, b->x);
  test::ok(b->y - a->y >= 0.75, "both allies get room on the first tick");
  run(s, 19);
  test::ok(b->y - a->y >= 0.95, "the allies keep their separation at rest");
}

CL_TEST("movement: a wave does not run into itself") {
  const auto s = scene(base::make<SceneOptions>({.waves = true}));
  run(s, s->ctx->rules->drones->firstWave + 90);
  const auto drones = s->world->entities.filter([&](base::Ref<Entity> e) { return e->kind == EntityKind::drone && e->team == 0; });
  test::equal(drones.length(), 6);
  for (const auto& a : drones) {
    for (const auto& b : drones) {
      if (a->id >= b->id) continue;
      const double d = base::sqrt(base::inexact::pow(a->x - b->x, 2) + base::inexact::pow(a->y - b->y, 2));
      test::ok(d >= (a->radius + b->radius) * 0.6, base::cat("drones ", a->id, " and ", b->id, " are ", d, " apart"));
    }
  }
}

}  // namespace cl::sim
