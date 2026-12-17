// A started attack goes through. Range decides whether a basic attack
// starts; a started attack is released on time and hits although the target walks out of range during the
// wind-up, and the Operative's own following neither ends nor restarts it.
#include "base/test.h"
#include "sim/systems/swing.h"
#include "sim/types.h"
#include "sim/world/entity.h"
#include "tests/sim/helpers.h"
#include "tests/sim/programs.h"

namespace cl::sim {
namespace {

struct DuelResult {
  base::Ref<Scene> s;
  base::Ref<Entity> a;
  base::Ref<Entity> b;
};
CL_FIELDS(DuelResult, s, a, b);

static base::Ref<DuelResult> duel(double gap);
static void runTo(base::Ref<Scene> s, double tick);

/** A attacks B, who stands `gap` metres away, and has just released its first attack. */
static base::Ref<DuelResult> duel(double gap) {
  const auto s = scene();
  const auto a = operative(s, A);
  const auto b = operative(s, B);
  place(s, a, 40, 20);
  place(s, b, 40 + gap, 20);
  b->maxHp = 100000;
  b->hp = 100000;
  orderAttack(s, A, b);
  for (double i = 0; i < 30 && a->atkReadyTick <= s->world->tick; i++) run(s, 1);
  test::ok(a->atkReadyTick > s->world->tick, "the first attack was released");
  return base::make<DuelResult>({.s = s, .a = a, .b = b});
}

static void runTo(base::Ref<Scene> s, double tick) {
  run(s, tick - s->world->tick);
}

CL_TEST("started attack: a target that walks out of range during the wind-up is still hit, and the Operative stands until the release") {
  const auto duelResult = duel(6);
  const auto s = duelResult->s;
  const auto a = duelResult->a;
  const auto b = duelResult->b;
  const double due = a->atkReadyTick;
  runTo(s, due - ATTACK_WINDUP_TICKS + 1);
  test::equal(a->swingTarget, b->id, "the attack started with the target in range");
  // The first attack has landed by now.
  const double before = b->hp;
  const double standX = a->x;
  // B walks away at 6 m/s and is out of range three ticks later.
  while (s->world->tick < due) {
    place(s, b, b->x + 0.2, 20);
    run(s, 1);
  }
  test::ok(!inAttackRange(a, b), "the target is out of range when the attack is due");
  test::equal(a->x, standX, "the Operative stood for its attack instead of following");
  run(s, 1);
  test::ok(a->atkReadyTick > due, "the attack was released on time");
  run(s, 20);
  test::ok(b->hp < before, base::cat("the attack hit (", before, " -> ", b->hp, ")"));
  test::ok(a->x > standX && inAttackRange(a, b), "after the release the Operative follows into range");
}

CL_TEST("started attack: a target that leaves range before the wind-up begins is followed, not attacked") {
  const auto duelResult = duel(6);
  const auto s = duelResult->s;
  const auto a = duelResult->a;
  const auto b = duelResult->b;
  const double ready = a->atkReadyTick;
  runTo(s, ready - ATTACK_WINDUP_TICKS - 2);
  place(s, b, 50, 20);
  runTo(s, ready + 1);
  test::equal(a->atkReadyTick, ready, "no attack started out of range");
  test::ok(a->x > 40.5, "the Operative follows its target");
  run(s, 40);
  test::ok(a->atkReadyTick > ready, "and attacks once it is in range again");
}

CL_TEST("started attack: the player's own move order ends it unreleased, and a lost target ends it") {
  const auto moved = duel(6);
  const double ready = moved->a->atkReadyTick;
  runTo(moved->s, ready - ATTACK_WINDUP_TICKS + 1);
  test::ok(send(moved->s, A, base::make<CommandMove>({.type = CommandTag::move, .x = 30, .y = 20})));
  runUntilApplied(moved->s);
  runTo(moved->s, ready + 10);
  test::equal(moved->a->atkReadyTick, ready, "no attack after the move order");
  test::equal(moved->a->swingTarget, 0);

  const auto duelResult = duel(6);
  const auto s = duelResult->s;
  const auto a = duelResult->a;
  const auto b = duelResult->b;
  const double due = a->atkReadyTick;
  runTo(s, due - ATTACK_WINDUP_TICKS + 1);
  b->prot = base::bitOr(b->prot, PROT_UNTARGETABLE);
  runTo(s, due + 5);
  test::equal(a->atkReadyTick, due, "an untargetable target ends the started attack");
}

CL_TEST("started attack: the cadence against a target in range stays one attack per cooldown") {
  const auto duelResult = duel(5);
  const auto s = duelResult->s;
  const auto a = duelResult->a;
  const base::Array<double> released = {};
  for (double i = 0; i < 200; i++) {
    const double ready = a->atkReadyTick;
    run(s, 1);
    if (a->atkReadyTick > ready) released.push(s->world->tick - 1);
  }
  test::ok(released.length() >= 6);
  for (double i = 1; i < released.length(); i++) test::equal(released[i] - released[i - 1], a->atkCooldown);
}

}  // namespace
}  // namespace cl::sim
