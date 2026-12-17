// Rules of attack orders: an escape ends the attack order (nothing turns the figure
// round to its old target), and basic attacks are targeted (they follow their target until they hit and are no
// projectiles for barriers).
#include <string>
#include <tuple>

#include "base/inexact.h"
#include "base/test.h"
#include "sim/programs/blocking.h"
#include "sim/programs/scaling.h"
#include "sim/programs/uptime.h"
#include "sim/types.h"
#include "tests/sim/helpers.h"
#include "tests/sim/programs.h"

namespace cl::sim {

namespace {
struct FightResult {
  base::Ref<Scene> s;
  base::Ref<Entity> a;
  base::Ref<Entity> b;
};
CL_FIELDS(FightResult, s, a, b);
}  // namespace

static base::Ref<FightResult> fight();
static double shots(base::Ref<Scene> s, base::Ref<Entity> e, double ticks);

static base::Ref<ProgramDef> DASH() {
  static thread_local const auto value = active("dash", {base::JsonObject{{"block", "mob.dash"}, {"distance", 8}, {"speed", 30}, {"toward", "aim"}}});
  return value;
}

static base::Ref<ProgramDef> BLINK() {
  static thread_local const auto value = active("blink", {base::JsonObject{{"block", "mob.blink"}, {"distance", 8}}});
  return value;
}

static base::Ref<ProgramDef> LEAP() {
  static thread_local const auto value = active("leap", {base::JsonObject{{"block", "mob.leap"}, {"distance", 8}, {"speed", 25}}});
  return value;
}

static base::Ref<ProgramDef> LUNGE() {
  static thread_local const auto value = active(
      "lunge", {base::JsonObject{
                   {"block", "del.target_enemy"},
                   {"range", 12},
                   {"effects", base::JsonArray{base::JsonObject{{"block", "mob.dash"}, {"distance", 10}, {"speed", 30}, {"toward", "target"}}}}}});
  return value;
}

/** A attacks B from 5 m with the attack order in force and at least one shot fired. */
static base::Ref<FightResult> fight() {
  const auto s = scene();
  const auto a = operative(s, A);
  const auto b = operative(s, B);
  equip(s, A, {DASH(), BLINK(), LEAP(), LUNGE()});
  place(s, a, 40, 20);
  place(s, b, 45, 20);
  b->maxHp = 100000;
  b->hp = 100000;
  orderAttack(s, A, b);
  run(s, 6);
  test::equal(a->order, ORDER_ATTACK);
  return base::make<FightResult>({.s = s, .a = a, .b = b});
}

/** Runs `ticks` and counts the basic attacks `e` released in that time (each one starts its attack timer anew). */
static double shots(base::Ref<Scene> s, base::Ref<Entity> e, double ticks) {
  double n = 0;
  for (double i = 0; i < ticks; i++) {
    const double ready = e->atkReadyTick;
    run(s, 1);
    if (e->atkReadyTick > ready) n++;
  }
  return n;
}

CL_TESTS() {
  for (const auto& escape : base::Array<std::string>{"dash", "blink", "leap"}) {
    test::add(base::cat("escape: a ", escape, " away ends the attack order; the Operative stays where it lands and does not attack again"), [=] {
      const auto fightResult = fight();
      const auto s = fightResult->s;
      const auto a = fightResult->a;
      test::equal(cast(s, A, escape, base::make<CastOptions>({.x = 20, .y = 20}))->reason, base::none);
      test::equal(a->order, ORDER_NONE, "the attack order ended with the escape");
      test::equal(a->targetId, 0);
      test::equal(shots(s, a, 60), 0, "no attack after the escape");
      test::ok(a->x < 33, base::cat("the Operative got away (", base::toFixed(a->x, 2), ")"));
      const double landed = a->x;
      test::equal(shots(s, a, 60), 0);
      test::equal(a->x, landed, "it does not walk back to the old target");
      test::equal(a->order, ORDER_NONE);
    });
  }
}

CL_TEST("escape: a dash during an attack-move ends the attack-move; no new target is taken afterwards") {
  const auto s = scene();
  const auto a = operative(s, A);
  const auto b = operative(s, B);
  equip(s, A, {DASH()});
  place(s, a, 40, 20);
  place(s, b, 45, 20);
  b->maxHp = 100000;
  b->hp = 100000;
  test::ok(send(s, A, base::make<CommandAttackMove>({.x = 47, .y = 20})));
  runUntilApplied(s);
  run(s, 3);
  test::equal(a->order, ORDER_ATTACK, "the attack-move took the enemy in range");
  test::equal(cast(s, A, "dash", base::make<CastOptions>({.x = 20, .y = 20}))->reason, base::none);
  test::equal(a->amActive, false);
  test::equal(shots(s, a, 90), 0, "no attack after the escape");
  test::equal(a->order, ORDER_NONE);
  test::ok(a->x < 33);
}

// After a gap closer towards a wall, away from the enemy for example, the figure must not walk back.
CL_TESTS() {
  for (const auto& escape : base::Array<std::string>{"dash", "blink", "leap"}) {
    for (const auto& [where, aim] : base::Array<std::tuple<std::string, base::Ref<CastOptions>>>{
             {"towards a wall", base::make<CastOptions>({.x = 40, .y = 8})}, {"into open ground", base::make<CastOptions>({.x = 24, .y = 20})}}) {
      test::add(base::cat("gap closer: after a ", escape, " ", where, " the Operative stands where it ended; the walk clicked before ends"), [=] {
        const auto fightResult = fight();
        const auto s = fightResult->s;
        const auto a = fightResult->a;
        test::ok(send(s, A, base::make<CommandMove>({.x = 56, .y = 21})));
        runUntilApplied(s);
        test::equal(a->order, ORDER_MOVE);
        test::equal(cast(s, A, escape, aim)->reason, base::none);
        test::equal(a->order, ORDER_NONE, "the walk ended with the cast");
        run(s, 30);
        const auto landed = base::make<Point>({.x = a->x, .y = a->y});
        test::ok(a->x < 41, base::cat("it went away from the clicked point (", base::toFixed(a->x, 2), ", ", base::toFixed(a->y, 2), ")"));
        run(s, 60);
        test::deepEqual(base::make<Point>({.x = a->x, .y = a->y}), landed, "and does not walk back");
      });
    }
  }
}

CL_TEST("gap closer: a walk clicked after the cast, in the same window or during the dash, is walked from where it landed") {
  for (const auto& later : base::Array<double>{0, 4}) {
    const auto fightResult = fight();
    const auto s = fightResult->s;
    const auto a = fightResult->a;
    test::ok(send(s, A, base::make<CommandMove>({.x = 56, .y = 21})));
    runUntilApplied(s);
    test::ok(send(s, A, base::make<CommandCast>({.program = "dash", .x = 40, .y = 8})));
    if (later > 0) runUntilApplied(s);
    run(s, later);
    test::ok(send(s, A, base::make<CommandMove>({.x = 30, .y = 17})));
    runUntilApplied(s);
    run(s, 30 * 4);
    test::ok(base::inexact::hypot(a->x - 30, a->y - 17) < 1,
             base::cat("it reached the point clicked after the cast (", base::toFixed(a->x, 2), ", ", base::toFixed(a->y, 2), ")"));
  }
}

CL_TEST("gap closer: a dash at the attacked unit keeps the attack order") {
  const auto fightResult = fight();
  const auto s = fightResult->s;
  const auto a = fightResult->a;
  const auto b = fightResult->b;
  place(s, b, 51, 20);
  test::equal(cast(s, A, "lunge", base::make<CastOptions>({.target = b}))->reason, base::none);
  test::equal(a->order, ORDER_ATTACK, "closing in on the target is no escape");
  test::equal(a->targetId, b->id);
}

CL_TEST("escape: a move order ends the attack; the Operative fires no further shot at the old target") {
  const auto fightResult = fight();
  const auto s = fightResult->s;
  const auto a = fightResult->a;
  test::ok(send(s, A, base::make<CommandMove>({.x = 20, .y = 20})));
  runUntilApplied(s);
  test::equal(a->targetId, 0);
  test::equal(shots(s, a, 90), 0);
  test::equal(a->order, ORDER_MOVE);
}

CL_TEST("targeted basic attack: a released shot follows a target that blinks out of range and hits it") {
  const auto fightResult = fight();
  const auto s = fightResult->s;
  const auto a = fightResult->a;
  const auto b = fightResult->b;
  a->atkReadyTick = s->world->tick;
  const double before = b->hp;
  base::Opt<base::Ref<Entity>> shot = base::none;
  for (double i = 0; i < 40 && !shot; i++) {
    run(s, 1);
    shot = s->world->entities.find(
        [&](base::Ref<Entity> e) { return e->kind == EntityKind::projectile && e->subtype == "basic" && e->srcId == a->id && !e->removed; });
  }
  test::ok(shot, "a shot is in flight");
  const double hp = b->hp;
  send(s, A, base::make<CommandStop>({}));
  place(s, b, 56, 23);
  test::ok(base::inexact::hypot(b->x - a->x, b->y - a->y) > a->atkRange * 2, "the target is far out of attack range");
  run(s, 90);
  test::ok(b->hp < hp, base::cat("the shot arrived (", before, " -> ", b->hp, ")"));
}

CL_TEST("targeted basic attack: an enemy projectile barrier does not stop it, a Program's shot is stopped") {
  const auto s = scene();
  const auto a = operative(s, A);
  const auto b = operative(s, B);
  const auto ward =
      active("ward",
             {base::JsonObject{{"block", "def.projectile_block"}, {"range", 4}, {"radius", 2}, {"seconds", 6}, {"integrity", 0}, {"follow", false}}});
  const auto bolt = active(
      "bolt", {base::JsonObject{{"block", "del.line"},
                                {"range", 16},
                                {"width", 0.6},
                                {"speed", 20},
                                {"onHit", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 120}, {"type", "override"}}}}}});
  equip(s, A, {bolt});
  equip(s, B, {ward});
  place(s, a, 40, 20);
  place(s, b, 45.5, 20);
  cast(s, B, "ward", base::make<CastOptions>({.x = 43, .y = 20}));
  const double hp0 = b->hp;
  cast(s, A, "bolt", base::make<CastOptions>({.x = 45.5, .y = 20}));
  run(s, 20);
  test::equal(b->hp, hp0, "the Program's shot was destroyed by the barrier");
  orderAttack(s, A, b);
  run(s, 30);
  test::ok(b->hp < hp0, "the basic attack passed the barrier and hit");
}

CL_TEST("targeted basic attack: only the target ends it (death, stasis); the attacker's death does not") {
  const auto dead = fight();
  dead->a->atkReadyTick = dead->s->world->tick;
  const auto inFlight = [&](base::Ref<Scene> s, base::Ref<Entity> a) {
    return s->world->entities.find(
        [&](base::Ref<Entity> e) { return e->kind == EntityKind::projectile && e->subtype == "basic" && e->srcId == a->id && !e->removed; });
  };
  for (double i = 0; i < 40 && !inFlight(dead->s, dead->a); i++) run(dead->s, 1);
  test::ok(inFlight(dead->s, dead->a));
  place(dead->s, dead->b, 56, 23);
  const double hp = dead->b->hp;
  dead->a->hp = 0;
  dead->a->alive = false;
  run(dead->s, 90);
  test::ok(dead->b->hp < hp, "the shot outlives its attacker");

  const auto frozen = fight();
  equip(frozen->s, B, {active("freeze", {base::JsonObject{{"block", "def.stasis"}, {"seconds", 2}}})});
  frozen->a->atkReadyTick = frozen->s->world->tick;
  for (double i = 0; i < 40 && !inFlight(frozen->s, frozen->a); i++) run(frozen->s, 1);
  place(frozen->s, frozen->b, 56, 23);
  send(frozen->s, A, base::make<CommandStop>({}));
  const double held = frozen->b->hp;
  cast(frozen->s, B, "freeze", base::make<CastOptions>({}), 2);
  test::equal(frozen->b->hp, held);
  test::equal(inFlight(frozen->s, frozen->a), base::none, "stasis ends the shot in flight");
}

}  // namespace cl::sim
