// Attacks are targeted: once cast they arrive, without a limit of range.
// Range decides whether an attack may start. Once it is launched at a
// body it follows that body and hits: no distance, no lifetime, no leaving of range ends it. One test per kind
// of attack, each against a target that flees, and the edge cases as they are decided:
// a dash, a blink and cover do not shake a shot off; the target's death, stasis
// and untargetability end it; a projectile barrier destroys a Program's shot and lets a basic attack pass.
#include "base/inexact.h"
#include "base/test.h"
#include "sim/systems/swing.h"
#include "sim/types.h"
#include "sim/world/entity.h"
#include "tests/sim/helpers.h"
#include "tests/sim/programs.h"

namespace cl::sim {
namespace {

struct PairResult {
  base::Ref<Scene> s;
  base::Ref<Entity> a;
  base::Ref<Entity> b;
};
CL_FIELDS(PairResult, s, a, b);

/** The shots in flight that `source` launched. */
base::Array<base::Ref<Entity>> flying(base::Ref<Scene> s, base::Ref<Entity> source) {
  return s->world->entities.filter([&](base::Ref<Entity> e) { return e->kind == EntityKind::projectile && e->srcId == source->id && !e->removed; });
}

/** A unit of team B that stands where it is put and has plenty of Integrity. */
base::Ref<Entity> dummy(base::Ref<Scene> s, double x, double y) {
  const auto d = addEntity(s->world, EntityKind::drone, "melee", 1, x, y);
  d->hp = 4000;
  d->maxHp = 4000;
  d->radius = 0.4;
  d->lane = 0;
  d->speed = 0;
  d->baseSpeed = 0;
  return d;
}

/** Moves `e` by (dx, dy) per tick for `ticks` ticks, the match running. */
void flee(base::Ref<Scene> s, base::Ref<Entity> e, double dx, double dy, double ticks) {
  for (double i = 0; i < ticks; i++) {
    place(s, e, e->x + dx, e->y + dy);
    run(s, 1);
  }
}

/** A and B on the lane, `gap` metres apart, B with Integrity to spare. */
base::Ref<PairResult> pair(double gap) {
  const auto s = duel(gap);
  const auto a = operative(s, A);
  const auto b = operative(s, B);
  b->maxHp = 100000;
  b->hp = 100000;
  return base::make<PairResult>({.s = s, .a = a, .b = b});
}

base::Ref<ProgramDef> bolt(double speed) {
  return active("bolt", {base::JsonObject{{"block", "del.target_enemy"}, {"range", 10}, {"speed", speed}, {"effects", base::JsonArray{HIT_50()}}}});
}

}  // namespace

CL_TEST("arrive: an Operative's shot follows a target that runs out of range and hits it") {
  const auto r = pair(5);
  const auto s = r->s;
  const auto a = r->a;
  const auto b = r->b;
  place(s, a, 24, 17);
  place(s, b, 29, 17);
  orderAttack(s, A, b);
  for (double i = 0; i < 40 && flying(s, a).length() == 0; i++) run(s, 1);
  test::equal(flying(s, a).length(), 1, "a shot is in flight");
  const double hp = b->hp;
  // B runs at 24 m/s, just slower than the shot (25 m/s), for a second: 24 m further away.
  flee(s, b, 0.8, 0, 30);
  test::ok(!inAttackRange(a, b) && b->x - a->x > 4 * a->atkRange, "the target is four attack ranges away");
  test::equal(flying(s, a)[0]->targetId, b->id, "the shot is still after it");
  test::equal(b->hp, hp, "and has not hit yet");
  run(s, 60);
  test::ok(b->hp < hp, base::cat("the shot arrived (", hp, " -> ", b->hp, ")"));
}

CL_TEST("arrive: an Operative's started strike lands although the target left its reach") {
  const auto r = pair(1.5);
  const auto s = r->s;
  const auto a = r->a;
  const auto b = r->b;
  a->projSpeed = 0;
  a->atkRange = 1.5;
  orderAttack(s, A, b);
  for (double i = 0; i < 40 && a->atkReadyTick <= s->world->tick; i++) run(s, 1);
  const double due = a->atkReadyTick;
  run(s, due - ATTACK_WINDUP_TICKS + 1 - s->world->tick);
  test::equal(a->swingTarget, b->id, "the strike started in reach");
  const double hp = b->hp;
  flee(s, b, 0.5, 0, due - s->world->tick);
  test::ok(!inAttackRange(a, b), "the target is out of reach when the strike is due");
  run(s, 2);
  test::ok(b->hp < hp, base::cat("the strike landed (", hp, " -> ", b->hp, ")"));
}

CL_TEST("arrive: a structure's shot follows a target that leaves its range") {
  const auto s = scene(base::make<SceneOptions>({.armedStructures = true}));
  const auto a = operative(s, A);
  const auto node = structure(s, "B.mid.outer");
  a->maxHp = 100000;
  a->hp = 100000;
  place(s, a, node->x - 8, node->y);
  for (double i = 0; i < 90 && flying(s, node).length() == 0; i++) run(s, 1);
  test::ok(flying(s, node).length() > 0, "the structure shot");
  const double hp = a->hp;
  place(s, a, node->x - 28, node->y);
  test::ok(!inAttackRange(node, a), "the target is far out of the structure's range");
  run(s, 60);
  test::ok(a->hp < hp, base::cat("the shot arrived (", hp, " -> ", a->hp, ")"));
}

CL_TEST("arrive: a targeted Program with a wind-up lands on a target that left its range") {
  const auto r = pair(8);
  const auto s = r->s;
  const auto b = r->b;
  equip(s, A, {targeted("zap", {HIT_50()}, 10, {{"castTime", 0.5}})});
  test::equal(cast(s, A, "zap", base::make<CastOptions>({.target = b}))->reason, base::none);
  place(s, b, 66, 20);
  test::equal(totalDamage(runLog(s, 20), b), 50);
}

CL_TEST("arrive: a homing shot has no range and no lifetime, it follows until it hits") {
  const auto r = pair(8);
  const auto s = r->s;
  const auto a = r->a;
  const auto b = r->b;
  equip(s, A, {bolt(5)});
  test::equal(cast(s, A, "bolt", base::make<CastOptions>({.target = b}))->reason, base::none);
  // B runs in a circle of 4 m at 6 m/s, faster than the shot flies (5 m/s), for twenty seconds: the shot
  // settles on a smaller circle behind it and cannot close in.
  auto log = runLog(s, 0);
  for (double i = 1; i <= 600; i++) {
    place(s, b, 40 + 4 * base::inexact::cos(i * 0.05), 17 + 4 * base::inexact::sin(i * 0.05));
    log = log.concat(runLog(s, 1));
  }
  test::equal(flying(s, a).length(), 1, "after twenty seconds the shot is still in flight");
  test::equal(totalDamage(log, b), 0);
  log = log.concat(runLog(s, 60));
  test::equal(totalDamage(log, b), 50, "the target stopped and the shot arrived");
  test::equal(flying(s, a).length(), 0);
}

CL_TEST("arrive: the extra bolts of a split follow the units they were sent at") {
  const auto r = pair(8);
  const auto s = r->s;
  const auto b = r->b;
  const auto d = dummy(s, 45, 19);
  const base::Json fan = base::JsonObject{{"block", "del.split"},
                                          {"count", 1},
                                          {"spread", 6},
                                          {"share", 0.5},
                                          {"speed", 10},
                                          {"affects", base::JsonArray{"operative", "drone"}},
                                          {"effects", base::JsonArray{HIT_50()}}};
  equip(s, A, {targeted("fan", {HIT_50(), fan})});
  const auto c = cast(s, A, "fan", base::make<CastOptions>({.target = b}));
  test::equal(c->reason, base::none);
  test::equal(totalDamage(c->log, b), 50);
  place(s, d, 64, 22);
  const auto log = c->log.concat(runLog(s, 120));
  test::equal(totalDamage(log, d), 25, "the bolt followed the unit 20 m and hit");
}

CL_TEST("arrive: a ricochet's leg follows the unit it picked and hits it alone") {
  const auto r = pair(6);
  const auto s = r->s;
  const auto a = r->a;
  const auto b = r->b;
  const auto d1 = dummy(s, 45, 20);
  const auto d2 = dummy(s, 43, 20);
  const base::Json ric = base::JsonObject{{"block", "del.line"},
                                          {"range", 12},
                                          {"width", 0.8},
                                          {"speed", 24},
                                          {"hit", base::JsonObject{{"block", "hit.bounce"}, {"bounces", 1}, {"bounceRange", 6}, {"falloff", 0.5}}},
                                          {"onHit", base::JsonArray{HIT_50()}}};
  equip(s, A, {active("ric", {ric})});
  auto log = cast(s, A, "ric", base::make<CastOptions>({.x = 44, .y = 17}))->log;
  for (double i = 0; i < 30 && totalDamage(log, b) == 0; i++) log = log.concat(runLog(s, 1));
  test::equal(totalDamage(log, b), 50, "the shot hit its first unit");
  const auto legs = flying(s, a);
  test::ok(legs.length() > 0 && legs[0]->targetId == d2->id, "the leg is launched at the nearest unit");
  // The picked unit steps 14 m aside, behind the other one: out of the bounce range and off the old line.
  place(s, d2, 56, 20);
  place(s, d1, 50, 19);
  log = log.concat(runLog(s, 60));
  test::equal(totalDamage(log, d2), 25, "the leg followed its unit and hit it");
  test::equal(totalDamage(log, d1), 0, "and passed the unit in between");
  test::equal(flying(s, a).length(), 0);
}

CL_TEST("arrive: a chain's delayed jump lands on a unit that left the jump range") {
  const auto r = pair(8);
  const auto s = r->s;
  const auto b = r->b;
  const auto d = dummy(s, 45, 19);
  const base::Json arc = base::JsonObject{{"block", "del.chain"},
                                          {"jumps", 1},
                                          {"jumpRange", 5},
                                          {"falloff", 1},
                                          {"delay", 0.5},
                                          {"affects", base::JsonArray{"operative", "drone"}},
                                          {"effects", base::JsonArray{HIT_50()}}};
  equip(s, A, {targeted("arc", {arc})});
  const auto c = cast(s, A, "arc", base::make<CastOptions>({.target = b}));
  test::equal(totalDamage(c->log, b), 50);
  test::equal(totalDamage(c->log, d), 0, "the jump is on its way");
  place(s, d, 64, 22);
  test::equal(totalDamage(runLog(s, 30), d), 50);
}

CL_TEST("arrive: an empowered attack carries its effect to a target that ran out of range") {
  const auto r = pair(5);
  const auto s = r->s;
  const auto a = r->a;
  const auto b = r->b;
  equip(s, A,
        {active("charge",
                {base::JsonObject{{"block", "del.attack"},
                                  {"count", 1},
                                  {"window", 5},
                                  {"onHit", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 30}, {"type", "override"}}}}}})});
  test::equal(cast(s, A, "charge")->reason, base::none);
  orderAttack(s, A, b);
  auto log = runLog(s, 0);
  for (double i = 0; i < 40 && flying(s, a).length() == 0; i++) log = log.concat(runLog(s, 1));
  test::equal(flying(s, a).length(), 1);
  place(s, b, 62, 20);
  place(s, a, 20, 17);
  log = log.concat(runLog(s, 90));
  const auto rider = log.filter([&](SimEvent e) {
    const auto damage = e.tryAs<SimEventDamage>();
    return damage && damage->targetId == b->id && damage->instance->programId == "charge";
  });
  test::equal(rider.length(), 1, "the empowered attack hit with its effect");
}

CL_TEST("arrive: a blink and cover do not shake a shot off") {
  const auto r = pair(8);
  const auto s = r->s;
  const auto a = r->a;
  const auto b = r->b;
  equip(s, A, {bolt(10)});
  test::equal(cast(s, A, "bolt", base::make<CastOptions>({.target = b}))->reason, base::none);
  // The target is 16 m further away from one tick to the next, as after a blink.
  place(s, b, 60, 17);
  auto log = runLog(s, 3);
  test::equal(flying(s, a).length(), 1, "the shot is still after it");
  // Then it stands in the cover patch, where A's team does not see it.
  place(s, b, 40, 24);
  test::equal(seenByTeam(b, a->team), false, "the target is hidden from the caster's team");
  log = log.concat(runLog(s, 90));
  test::equal(totalDamage(log, b), 50, "the shot hit the hidden target");
  test::equal(flying(s, a).length(), 0);
}

CL_TEST("arrive: only the target ends a shot: its death, stasis or untargetability") {
  const auto dead = pair(8);
  equip(dead->s, A, {bolt(10)});
  test::equal(cast(dead->s, A, "bolt", base::make<CastOptions>({.target = dead->b}))->reason, base::none);
  test::equal(flying(dead->s, dead->a).length(), 1);
  dead->b->hp = 0;
  dead->b->alive = false;
  run(dead->s, 2);
  test::equal(flying(dead->s, dead->a).length(), 0, "the shot ends with its target");

  const auto gone = pair(8);
  equip(gone->s, A, {bolt(10)});
  test::equal(cast(gone->s, A, "bolt", base::make<CastOptions>({.target = gone->b}))->reason, base::none);
  gone->b->prot = base::bitOr(gone->b->prot, PROT_UNTARGETABLE);
  const auto log = runLog(gone->s, 60);
  test::equal(flying(gone->s, gone->a).length(), 0, "an untargetable target loses the shot");
  test::equal(totalDamage(log, gone->b), 0);

  // The attacker's death does not end it.
  const auto orphan = pair(8);
  equip(orphan->s, A, {bolt(10)});
  test::equal(cast(orphan->s, A, "bolt", base::make<CastOptions>({.target = orphan->b}))->reason, base::none);
  orphan->a->hp = 0;
  orphan->a->alive = false;
  place(orphan->s, orphan->b, 56, 20);
  test::equal(totalDamage(runLog(orphan->s, 90), orphan->b), 50, "the shot outlives its caster");
}

CL_TEST("arrive: a projectile barrier destroys a Program's homing shot and its ricochet, a basic attack passes") {
  const auto r = pair(8);
  const auto s = r->s;
  const auto a = r->a;
  const auto b = r->b;
  const auto ward =
      active("ward",
             {base::JsonObject{{"block", "def.projectile_block"}, {"range", 4}, {"radius", 2}, {"seconds", 8}, {"integrity", 0}, {"follow", false}}});
  equip(s, A, {bolt(10)});
  equip(s, B, {ward});
  test::equal(cast(s, B, "ward", base::make<CastOptions>({.x = 41, .y = 17}))->reason, base::none);
  const auto c = cast(s, A, "bolt", base::make<CastOptions>({.target = b}), 60);
  test::equal(totalDamage(c->log, b), 0, "the barrier destroyed the homing shot");
  test::equal(flying(s, a).length(), 0);
  place(s, b, 41.5, 17);
  orderAttack(s, A, b);
  const auto log = runLog(s, 45);
  test::ok(totalDamage(log, b) > 0, "the basic attack passed the barrier");
}

}  // namespace cl::sim
