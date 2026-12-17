#include "sim/systems/drones.h"
#include "base/inexact.h"
#include "base/test.h"
#include "sim/types.h"
#include "sim/world/entity.h"
#include "tests/sim/helpers.h"

namespace cl::sim {

static base::Array<base::Ref<Entity>> drones(base::Ref<Scene> s, base::Opt<double> team = base::none);

static base::Array<base::Ref<Entity>> drones(base::Ref<Scene> s, base::Opt<double> team) {
  return s->world->entities.filter([&](base::Ref<Entity> e) { return e->kind == EntityKind::drone && (!team.has() || e->team == *team); });
}

CL_TEST("drones: a wave per lane and team every 30 s, the first after firstWaveSeconds (30 s)") {
  const auto s = scene(base::make<SceneOptions>({.waves = true}));
  run(s, s->ctx->rules->drones->firstWave);
  test::equal(drones(s).length(), 0, "no Drones before the first wave");
  run(s, 1);
  test::equal(drones(s, 0).length(), 6);
  test::equal(drones(s, 1).length(), 6);
  for (const auto& team : base::Array<double>{0, 1}) {
    test::deepEqual(drones(s, team).map([&](base::Ref<Entity> d) { return d->subtype; }).sort(),
                    base::Array<std::string>{"melee", "melee", "melee", "ranged", "ranged", "ranged"});
  }
  test::equal(s->world->lanes[0]->wavesSpawned, 1);
  run(s, 899);
  test::equal(s->world->lanes[0]->wavesSpawned, 1);
  run(s, 1);
  test::equal(s->world->lanes[0]->wavesSpawned, 2);
}

CL_TEST("drones: starting values of the three types") {
  const auto s = scene();
  const auto melee = createDrone(s->ctx, s->world, 0, 0, DroneType::melee, 20, 24);
  const auto ranged = createDrone(s->ctx, s->world, 0, 0, DroneType::ranged, 21, 24);
  const auto siege = createDrone(s->ctx, s->world, 0, 0, DroneType::siege, 22, 24);
  test::deepEqual(base::Array<double>{melee->maxHp, melee->atkDamage, melee->atkRange, melee->reward}, base::Array<double>{300, 12, 1.5, 20});
  test::deepEqual(base::Array<double>{ranged->maxHp, ranged->atkDamage, ranged->atkRange, ranged->reward}, base::Array<double>{200, 20, 6, 16});
  test::deepEqual(base::Array<double>{siege->maxHp, siege->atkDamage, siege->atkRange, siege->reward}, base::Array<double>{700, 40, 9, 45});
  test::equal(melee->speed, 3.5 / 30);
  test::equal(melee->projSpeed, 0);
  test::ok(ranged->projSpeed > 0);
}

CL_TEST("drones: a siege Drone every third wave, more while the enemy Gate is down") {
  const auto s = scene();
  test::equal(siegeCount(s->ctx, s->world, 0, 0, 1), 0);
  test::equal(siegeCount(s->ctx, s->world, 0, 0, 2), 0);
  test::equal(siegeCount(s->ctx, s->world, 0, 0, 3), 1);
  test::equal(siegeCount(s->ctx, s->world, 0, 0, 6), 1);
  structure(s, "B.mid.gate")->alive = false;
  test::equal(siegeCount(s->ctx, s->world, 0, 0, 1), 1, "team A's waves are reinforced while B's Gate is down");
  test::equal(siegeCount(s->ctx, s->world, 0, 0, 3), 2);
  test::equal(siegeCount(s->ctx, s->world, 1, 0, 1), 0, "team B's waves are not");
}

CL_TEST("drones: the third wave really contains the siege Drone") {
  const auto s = scene(base::make<SceneOptions>({.waves = true}));
  run(s, s->ctx->rules->drones->firstWave + 2 * 900 + 1);
  test::equal(s->world->lanes[0]->wavesSpawned, 3);
  const auto newest = drones(s).filter([&](base::Ref<Entity> d) { return d->subtype == "siege"; });
  test::equal(newest.length(), 2, "one per team");
}

CL_TEST("drones: the team that is created first alternates from wave to wave") {
  const auto s = scene(base::make<SceneOptions>({.waves = true}));
  run(s, s->ctx->rules->drones->firstWave + 1);
  const double firstOfWave1 = base::min(drones(s).map([&](base::Ref<Entity> d) { return d->id; }));
  const auto team1 = (*getEntity(s->world, firstOfWave1))->team;
  const auto seen = base::Set<double>::from(drones(s).map([&](base::Ref<Entity> d) { return d->id; }));
  run(s, 900);
  const auto wave2 = drones(s).filter([&](base::Ref<Entity> d) { return !seen.has(d->id); });
  const auto team2 = (*getEntity(s->world, base::min(wave2.map([&](base::Ref<Entity> d) { return d->id; }))))->team;
  test::notEqual(team1, team2);
}

CL_TEST("drones: an unopposed Drone walks its lane and attacks the first vulnerable structure") {
  const auto s = scene();
  const auto d = createDrone(s->ctx, s->world, 0, 0, DroneType::melee, 14, 20);
  const auto outer = structure(s, "B.mid.outer");
  run(s, 20 * 30);
  test::equal(d->targetId, outer->id);
  test::ok(outer->hp < outer->maxHp, "the Node takes damage");
  const double dist = base::sqrt(base::inexact::pow(d->x - outer->x, 2) + base::inexact::pow(d->y - outer->y, 2));
  test::ok(dist <= 1.5 + outer->radius + 1e-9, base::cat("in melee range, ", dist));
}

CL_TEST("drones: target order is Drones, then structures, then Operatives; siege Drones take structures first") {
  const auto s = scene();
  const auto enemyOp = operative(s, 2);
  place(s, enemyOp, 46, 22);
  const auto enemyDrone = createDrone(s->ctx, s->world, 1, 0, DroneType::melee, 47, 18);
  const auto melee = createDrone(s->ctx, s->world, 0, 0, DroneType::melee, 45, 20);
  const auto siege = createDrone(s->ctx, s->world, 0, 0, DroneType::siege, 44, 20);
  place(s, enemyDrone, 47, 18);
  // Hold the enemy Drone in place so that distances stay as staged.
  enemyDrone->speed = 0;
  run(s, 12);
  test::equal(melee->targetId, enemyDrone->id, "an ordinary Drone picks the enemy Drone");
  test::equal(siege->targetId, structure(s, "B.mid.outer")->id, "a siege Drone picks the structure");
  hit(s, enemyDrone, 1000, melee);
  run(s, 12);
  test::equal(melee->targetId, structure(s, "B.mid.outer")->id, "with no Drone left, the structure comes before the Operative");
  structure(s, "B.mid.outer")->alive = false;
  structure(s, "B.mid.gate")->alive = false;
  run(s, 12);
  test::equal(melee->targetId, enemyOp->id, "the Operative is last");
}

CL_TEST("drones: they do not attack what their team cannot see") {
  const auto s = scene();
  const auto hidden = operative(s, 2);
  place(s, hidden, 40, 24);
  const auto d = createDrone(s->ctx, s->world, 0, 0, DroneType::ranged, 38, 20);
  place(s, d, 38, 20);
  run(s, 30);
  test::notEqual(d->targetId, hidden->id, "an Operative in cover is no target from outside");
  test::equal(hidden->hp, 600);
}

CL_TEST("drones: optional growth scales Integrity and damage of new Drones with match time") {
  const auto s =
      scene(base::make<SceneOptions>({.balance = base::Record<base::Json>{{"drones", base::Record<base::Json>{{"growthPerMinute", 0.1}}}}}));
  s->world->tick = 10 * 60 * 30;
  const auto d = createDrone(s->ctx, s->world, 0, 0, DroneType::melee, 20, 24);
  test::equal(d->maxHp, 600);
  test::equal(d->atkDamage, 24);
}

}  // namespace cl::sim
