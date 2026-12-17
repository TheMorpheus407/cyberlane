// When an enemy attacks an Operative, its lane Drones focus the attacker. An enemy Operative that damages
// an Operative draws the fire of that Operative's lane Drones within their acquisition range of it for 3 s, renewed
// by every hit, as long as it stays within their leash and a target they may fight; then they go back to their
// own choice, or march on (droneMarch.test.ts).
#include "sim/systems/droneAggro.h"
#include "base/inexact.h"
#include "base/test.h"
#include "sim/context.h"
#include "sim/systems/drones.h"
#include "sim/systems/step.h"
#include "sim/types.h"
#include "sim/world/entity.h"
#include "sim/world/world.h"
#include "tests/sim/helpers.h"

namespace cl::sim {

static base::Ref<Entity> drone(base::Ref<Scene> s, double team, double x, double y);
static bool until(base::Ref<Scene> s, base::Fn<bool()> pred, double ticks);

static base::Ref<Entity> drone(base::Ref<Scene> s, double team, double x, double y) {
  const auto d = createDrone(s->ctx, s->world, team, 0, DroneType::ranged, x, y);
  d->speed = 0;
  d->maxHp = d->hp = 100000;
  return d;
}

/** Runs until `pred` holds (at most `ticks`); returns whether it did. */
static bool until(base::Ref<Scene> s, base::Fn<bool()> pred, double ticks) {
  for (double i = 0; i < ticks && !pred(); i++) run(s, 1);
  return pred();
}

CL_TEST("drone aggro: an enemy Operative that hits an Operative draws the fire of the Drones around it, for 3 s after its last hit") {
  const auto s = scene();
  const auto a = operative(s, 0);
  const auto b = operative(s, 2);
  a->maxHp = a->hp = b->maxHp = b->hp = 100000;
  place(s, a, 40, 20);
  place(s, b, 45, 20);
  const auto near = drone(s, 0, 41, 18);
  const auto behind = drone(s, 0, 38, 21);
  const auto far = drone(s, 0, 28.5, 20);
  const auto foeDrone = drone(s, 1, 36.5, 20);
  refreshDerived(s->ctx, s->world);
  run(s, 12);
  test::equal(near->targetId, foeDrone->id, "the Drones fight the enemy Drone first");
  test::equal(behind->targetId, foeDrone->id);

  orderAttack(s, 2, a);
  test::ok(until(s, [&] { return near->targetId == b->id; }, 30), "the Drone next to the attacked Operative takes the attacker");
  test::equal(behind->targetId, b->id, "so does the one behind it");
  test::notEqual(far->targetId, b->id, "a Drone further away than its acquisition range does not");
  const double hp = b->hp;
  run(s, 45);
  test::ok(b->hp < hp, "the attacker takes the Drones' fire");

  // The attacker stops: 3 s after its last hit the Drones go back to their own choice.
  test::ok(send(s, 2, base::make<CommandStop>({})));
  runUntilApplied(s);
  const double lastHit = s->world->tick;
  run(s, base::round(DRONE_AGGRO_SECONDS * 30) - 40);
  test::equal(near->targetId, b->id, "the call still holds shortly before it runs out");
  test::ok(until(s, [&] { return near->targetId == foeDrone->id; }, 60), "then the Drone fights the enemy Drone again");
  test::ok(s->world->tick - lastHit <= base::round(DRONE_AGGRO_SECONDS * 30) + 20);
}

CL_TEST("drone aggro: the call ends when the attacker leaves the leash or becomes untargetable; hitting a Drone calls nobody") {
  const auto s = scene();
  const auto a = operative(s, 0);
  const auto b = operative(s, 2);
  a->maxHp = a->hp = b->maxHp = b->hp = 100000;
  place(s, a, 40, 20);
  place(s, b, 45, 20);
  const auto near = drone(s, 0, 41, 18);
  const auto foeDrone = drone(s, 1, 36.5, 20);
  refreshDerived(s->ctx, s->world);
  orderAttack(s, 2, a);
  test::ok(until(s, [&] { return near->targetId == b->id; }, 30));
  place(s, b, 60, 20);
  run(s, 12);
  test::equal(near->aggroId, 0, "out of the leash (acquisition range plus 4 m), the call is over");
  test::equal(near->targetId, foeDrone->id);

  place(s, b, 45, 20);
  orderAttack(s, 2, a);
  test::ok(until(s, [&] { return near->targetId == b->id; }, 30));
  b->prot = base::bitOr(b->prot, PROT_UNTARGETABLE);
  run(s, 12);
  test::notEqual(near->targetId, b->id, "an untargetable attacker is dropped");
  b->prot = base::bitAnd(b->prot, base::bitNot(PROT_UNTARGETABLE));

  send(s, 2, base::make<CommandStop>({}));
  runUntilApplied(s);
  run(s, 30 * 4);
  orderAttack(s, 2, near);
  run(s, 60);
  test::notEqual(near->targetId, b->id, "an Operative that hits a Drone draws no Drone's fire");
}

CL_TEST(
    "drone aggro, a match on backstreet: an Operative that attacks its enemy at the enemy's wave is focused, and the wave marches on when it runs") {
  const auto ctx = createContext(loadMap("backstreet"), loadBalance(), loadModes()["1v1"]);
  const auto s = base::make<Scene>({.ctx = ctx, .world = createWorld(ctx, 1)});
  for (const auto& st : s->world->structures) st->atkDamage = 0;
  const auto a = operative(s, 0);
  const auto b = operative(s, 1);
  a->maxHp = a->hp = b->maxHp = b->hp = 100000;
  run(s, ctx->rules->drones->firstWave + 60);
  const auto wave = s->world->entities.filter([&](base::Ref<Entity> e) { return e->kind == EntityKind::drone && e->team == 0 && e->alive; });
  test::equal(wave.length(), 6, "team A's first wave is out");
  const auto route = ctx->routes[0][0];
  const auto lead = wave.slice(1).reduce(
      [&](base::Ref<Entity> p, base::Ref<Entity> q) { return routeProgress(route, q->x, q->y) > routeProgress(route, p->x, p->y) ? q : p; }, wave[0]);
  // A stands at its wave; B comes up the lane in front of it and attacks A.
  place(s, a, lead->x, lead->y + 1.5);
  place(s, b, lead->x + 5, lead->y + 1.5);
  orderAttack(s, 1, a);
  test::ok(until(
               s, [&] { return wave.filter([&](base::Ref<Entity> d) { return d->targetId == b->id; }).length() >= 4; }, 45),
           "the wave turns on the attacker");
  const double hp = b->hp;
  run(s, 60);
  test::ok(b->hp < hp, base::cat("the attacker takes the wave's fire (", hp, " -> ", b->hp, ")"));

  // B runs home: once it is out of the leash the wave marches on, and no Drone walks back along the lane.
  const auto home = *getEntity(s->world, b->id);
  test::ok(send(s, 1, base::make<CommandMove>({.x = ctx->bases[1]->spawns[0]->x, .y = ctx->bases[1]->spawns[0]->y})));
  runUntilApplied(s);
  const base::Map<double, double> best;
  for (const auto& d : wave) best.set(d->id, -base::Infinity);
  double backs = 0;
  for (double i = 0; i < 30 * 8; i++) {
    run(s, 1);
    for (const auto& d : wave) {
      if (!d->alive) continue;
      const double p = routeProgress(route, d->x, d->y);
      if (d->targetId != 0) {
        best.set(d->id, -base::Infinity);
        continue;
      }
      const double was = *best.get(d->id);
      if (was > -base::Infinity && p < was - 0.75) backs++;
      best.set(d->id, base::max(was, p));
    }
  }
  test::ok(base::inexact::hypot(home->x - lead->x, home->y - lead->y) > 12, "the attacker got away");
  test::ok(wave.every([&](base::Ref<Entity> d) { return d->targetId != b->id; }), "nobody chases it any more");
  test::equal(backs, 0, "no Drone walked back along the lane");
}

}  // namespace cl::sim
