#include <string>

#include "base/inexact.h"
#include "base/test.h"
#include "sim/systems/damage.h"
#include "sim/systems/drones.h"
#include "sim/systems/events.h"
#include "tests/sim/helpers.h"

namespace cl::sim {
namespace {

struct DuelResult {
  base::Ref<Scene> s;
  base::Ref<Entity> a;
  base::Ref<Entity> b;
};
CL_FIELDS(DuelResult, s, a, b);

static base::Ref<DuelResult> duel();

/** Two enemy Operatives five metres apart in the middle of the lane. */
static base::Ref<DuelResult> duel() {
  const auto s = scene();
  const auto a = operative(s, 0);
  const auto b = operative(s, 2);
  place(s, a, 36, 20);
  place(s, b, 41, 20);
  return base::make<DuelResult>({.s = s, .a = a, .b = b});
}

CL_TEST("damage: mitigation by damage type") {
  test::equal(mitigate(100, 50, DamageType::kinetic, 20, 0), (50 * 100) / 120.0);
  test::equal(mitigate(100, 50, DamageType::tech, 20, 0), 50, "Tech damage meets Firewall, not Plating");
  test::equal(mitigate(100, 50, DamageType::tech, 0, 100), 25);
  test::equal(mitigate(100, 50, DamageType::override_, 300, 300), 50, "Override ignores both");
  test::equal(mitigate(100, 50, DamageType::kinetic, -40, 0), 50, "negative defence does not amplify");
}

CL_TEST("combat: a basic attack is a projectile with flight time") {
  const auto duelResult = duel();
  const auto s = duelResult->s;
  const auto a = duelResult->a;
  const auto b = duelResult->b;
  orderAttack(s, 0, b);
  const auto shot = s->world->entities.find([&](base::Ref<Entity> e) { return e->kind == EntityKind::projectile; });
  test::ok(shot.has(), "the attack launched a projectile");
  test::equal((*shot)->srcId, a->id);
  test::equal(b->hp, 600, "nothing has hit yet");
  double ticks = 0;
  while (b->hp == 600 && ticks < 30) {
    run(s, 1);
    ticks++;
  }
  // 4.5 m to the target's edge at 25 m/s: five or six ticks.
  test::ok(ticks >= 4 && ticks <= 7, base::cat("impact after ", ticks, " ticks"));
  test::ok(base::abs(600 - b->hp - (50 * 100) / 120.0) < 0.1, "50 Kinetic against 20 Plating (regeneration aside)");
  test::ok(!s->world->entities.some([&](base::Ref<Entity> e) { return e->kind == EntityKind::projectile; }), "the projectile is gone after the hit");
}

CL_TEST("combat: attack rate is one attack per second for the base Operative") {
  const auto duelResult = duel();
  const auto s = duelResult->s;
  const auto b = duelResult->b;
  orderAttack(s, 0, b);
  run(s, 5 * 30);
  const double hits = base::round((600 - b->hp) / ((50 * 100) / 120.0));
  test::ok(hits == 5 || hits == 6, base::cat(hits, " hits in five seconds"));
}

CL_TEST("combat: an attacker out of range closes in first") {
  const auto duelResult = duel();
  const auto s = duelResult->s;
  const auto a = duelResult->a;
  const auto b = duelResult->b;
  place(s, a, 22, 20);
  orderAttack(s, 0, b);
  run(s, 30);
  test::equal(b->hp, 600);
  test::ok(a->x > 23, "walking towards the target");
  run(s, 5 * 30);
  test::ok(b->hp < 600, "attacking once in range");
  const double d = base::sqrt(base::inexact::pow(a->x - b->x, 2) + base::inexact::pow(a->y - b->y, 2));
  test::ok(d <= 6.5 + 1e-9 && d > 5, base::cat("stops at range, distance ", d));
}

CL_TEST("combat: every damage instance carries its source and origin") {
  const auto duelResult = duel();
  const auto s = duelResult->s;
  const auto a = duelResult->a;
  const auto b = duelResult->b;
  orderAttack(s, 0, b);
  base::Opt<SimEvent> found;
  for (double i = 0; i < 30 && !found; i++) {
    run(s, 1);
    found = s->world->events.find([&](SimEvent e) { return e.is<SimEventDamage>(); });
  }
  test::ok(found && (*found).is<SimEventDamage>());
  const auto foundDamage = (*found).as<SimEventDamage>();
  test::equal(foundDamage->targetId, b->id);
  test::equal(foundDamage->instance->attackerId, a->id);
  test::equal(foundDamage->instance->attackerSeat, 0);
  test::equal(foundDamage->instance->attackerTeam, 0);
  test::equal(foundDamage->instance->sourceKind, SourceKind::basicAttack);
  test::equal(foundDamage->instance->type, DamageType::kinetic);
  test::equal(foundDamage->instance->programId, base::none);
  test::ok(base::abs(foundDamage->amount - (50 * 100) / 120.0) < 1e-9, "the event reports the damage actually taken");
}

CL_TEST("combat: source kinds distinguish Operatives, Drones, structures and neutrals") {
  const auto s = scene(base::make<SceneOptions>({.armedStructures = true}));
  const auto b = operative(s, 2);
  place(s, b, 36, 20);
  const auto drone = createDrone(s->ctx, s->world, 0, 0, DroneType::melee, 35, 21);
  place(s, drone, 35, 21);
  run(s, 90);
  const base::Set<std::string> kinds;
  for (double i = 0; i < 90; i++) {
    run(s, 1);
    for (const auto& e : s->world->events) {
      if (const auto damage = e.tryAs<SimEventDamage>(); damage && damage->targetId == b->id) {
        kinds.add(base::str(damage->instance->sourceKind));
      }
    }
  }
  test::ok(kinds.has("drone"), "hit by the Drone");
  test::ok(kinds.has("structure"), "hit by the outer Node");
}

CL_TEST("combat: a projectile is lost when its target dies, and outlives its attacker") {
  const auto first = duel();
  orderAttack(first->s, 0, first->b);
  first->b->alive = false;
  run(first->s, 10);
  test::ok(!first->s->world->entities.some([&](base::Ref<Entity> e) { return e->kind == EntityKind::projectile; }), "lost");
  test::equal(first->b->hp, 600);

  const auto second = duel();
  orderAttack(second->s, 0, second->b);
  second->a->alive = false;
  run(second->s, 10);
  test::ok(second->b->hp < 600, "the shot of a dead attacker still lands");
}

CL_TEST("combat: two units can kill each other in the same tick") {
  const auto duelResult = duel();
  const auto s = duelResult->s;
  const auto a = duelResult->a;
  const auto b = duelResult->b;
  a->hp = 10;
  b->hp = 10;
  send(s, 0, base::make<CommandAttack>({.type = CommandTag::attack, .target = aliasFor(s, 0, b)}));
  send(s, 2, base::make<CommandAttack>({.type = CommandTag::attack, .target = aliasFor(s, 2, a)}));
  runUntilApplied(s);
  run(s, 12);
  test::equal(a->alive, false);
  test::equal(b->alive, false);
  test::equal(s->world->players[0]->kills, 1);
  test::equal(s->world->players[2]->kills, 1);
  test::equal(s->world->players[0]->deaths, 1);
  test::equal(s->world->players[2]->deaths, 1);
}

CL_TEST("combat: melee hits land in the tick of the attack") {
  const auto s = scene();
  const auto b = operative(s, 2);
  place(s, b, 40, 20);
  const auto drone = createDrone(s->ctx, s->world, 0, 0, DroneType::melee, 39, 20);
  place(s, drone, 39, 20);
  double fired = -1;
  for (double i = 0; i < 30 && fired < 0; i++) {
    const double before = b->hp;
    run(s, 1);
    if (b->hp < before) fired = i;
  }
  test::ok(fired >= 0, "the Drone attacks an Operative when nothing else is near");
  test::ok(!s->world->entities.some([&](base::Ref<Entity> e) { return e->kind == EntityKind::projectile; }), "no projectile for a melee attack");
  // 12 Kinetic at the wave rule's 85 % on Operatives, against 20 Plating (regeneration aside).
  const double factor = s->ctx->rules->waves->droneOperativeDamageFactor.orElse(1);
  test::ok(base::abs(600 - b->hp - (12 * factor * 100) / 120) < 0.1, base::cat("a melee Drone's hit on an Operative: ", 600 - b->hp));
}

CL_TEST("combat: no friendly fire; own Drones only with the explicit switch") {
  const auto s = scene();
  const auto a = operative(s, 0);
  const auto ally = operative(s, 1);
  place(s, a, 36, 20);
  place(s, ally, 38, 20);
  const auto own = createDrone(s->ctx, s->world, 0, 0, DroneType::melee, 37, 22);
  place(s, own, 37, 22);

  send(s, 0, base::make<CommandAttack>({.type = CommandTag::attack, .target = aliasFor(s, 0, ally)}));
  runUntilApplied(s);
  test::equal(privateEvents(s, 0, "rejected")[0]["reason"], "friendly");

  send(s, 0, base::make<CommandAttack>({.type = CommandTag::attack, .target = aliasFor(s, 0, own)}));
  runUntilApplied(s);
  test::equal(privateEvents(s, 0, "rejected")[0]["reason"], "ownDroneNeedsAllowOwn");
  run(s, 60);
  test::equal(own->hp, 300);

  orderAttack(s, 0, own, true);
  run(s, 60);
  test::ok(own->hp < 300, "with allowOwn the own Drone can be attacked");

  send(s, 0, base::make<CommandAttack>({.type = CommandTag::attack, .target = aliasFor(s, 0, a)}));
  runUntilApplied(s);
  test::equal(privateEvents(s, 0, "rejected")[0]["reason"], "self");
}

CL_TEST("combat: damage to an invulnerable or placeholder target has no effect") {
  const auto s = scene();
  const auto a = operative(s, 0);
  const auto gate = s->world->structures[4];
  test::equal(gate->subtype, "gate");
  hit(s, gate, 500, a);
  test::equal(gate->hp, gate->maxHp, "the Gate is protected while the outer Node stands");
}

}  // namespace
}  // namespace cl::sim
