// Concealment: a player who walks into the brush must see that the own figure becomes invisible, and an
// attack out of the brush makes the attacker visible for a few seconds. The core tells a team which of its own
// Operatives are hidden from the enemy right now (`hidden`), and an Operative that attacks or casts is not hidden
// by cover for `revealAfterActTicks` from the release, also when it stays in the cover.
#include "base/base.h"
#include "base/inexact.h"
#include "base/test.h"
#include "sim/systems/vision.h"
#include "sim/types.h"
#include "tests/sim/helpers.h"
#include "tests/sim/programs.h"

namespace cl::sim {

namespace {
struct CoverDuelResult {
  base::Ref<Scene> s;
  base::Ref<Entity> hider;
  base::Ref<Entity> foe;
};
CL_FIELDS(CoverDuelResult, s, hider, foe);
}  // namespace

static bool seenByEnemy(base::Ref<Entity> e);
static bool stepReleased(base::Ref<Scene> s, base::Ref<Entity> e);
static base::Ref<CoverDuelResult> coverDuel();

/** True if the other team sees `e` right now. */
static bool seenByEnemy(base::Ref<Entity> e) {
  return base::bitAnd(e->seenBy, e->team == 0 ? 2 : 1) != 0;
}

/** Runs one tick and reports whether `e` released a basic attack in it (a release starts its attack timer anew). */
static bool stepReleased(base::Ref<Scene> s, base::Ref<Entity> e) {
  const double ready = e->atkReadyTick;
  run(s, 1);
  return e->atkReadyTick > ready;
}

/** The test map's cover patch is centred at (40, 24), 6 m by 3 m. */
static base::Ref<CoverDuelResult> coverDuel() {
  const auto s = scene();
  const auto hider = operative(s, A);
  const auto foe = operative(s, B);
  place(s, hider, 40, 24);
  place(s, foe, 36, 20.5);
  test::equal(hider->coverId, 0, "the hider stands in the patch");
  return base::make<CoverDuelResult>({.s = s, .hider = hider, .foe = foe});
}

CL_TEST("concealment: in cover with the enemy outside the patch, the own view says hidden and the enemy sees nothing") {
  const auto coverDuelResult = coverDuel();
  const auto s = coverDuelResult->s;
  const auto hider = coverDuelResult->hider;
  const auto foe = coverDuelResult->foe;
  test::equal(seenByEnemy(hider), false);
  test::equal(view(s, A)->self->hidden, true);
  test::equal(view(s, A)->self->inCover, true);
  const auto own = view(s, A)->entities.find([&](base::Ref<EntityView> e) { return e->id == view(s, A)->self->id; });
  test::equal(own ? base::Opt<bool>((*own)->hidden) : base::none, true, "the own entity carries the flag as well");
  test::equal(view(s, B)->entities.some([&](base::Ref<EntityView> e) { return e->kind == EntityViewKind::operative && e->team == ViewTeam::A; }),
              false, "the enemy sees nothing");
  // Out of the patch: not concealed, whether seen or not.
  place(s, hider, 40, 20);
  test::equal(view(s, A)->self->hidden, false);
  // The enemy steps into the same patch: it sees the hider, and the flag says so.
  place(s, hider, 40, 24);
  place(s, foe, 42, 24.5);
  test::equal(seenByEnemy(hider), true);
  test::equal(view(s, A)->self->hidden, false, "an enemy inside the same patch reveals it");
}

CL_TEST("concealment: an attack from cover shows the attacker for the reveal time, then cover hides it again") {
  const auto coverDuelResult = coverDuel();
  const auto s = coverDuelResult->s;
  const auto hider = coverDuelResult->hider;
  const auto foe = coverDuelResult->foe;
  const double reveal = s->ctx->rules->revealAfterActTicks;
  test::equal(reveal, 60, "two seconds (content/balance.json, operative.revealAfterActSeconds)");
  foe->maxHp = foe->hp = 100000;
  orderAttack(s, A, foe);
  double release = -1;
  for (double i = 0; i < 60 && release < 0; i++)
    if (stepReleased(s, hider)) release = s->world->tick - 1;
  test::ok(release >= 0, "the attack left");
  // One shot only: the hider stops and stays in the patch.
  send(s, A, base::make<CommandStop>({}));
  const base::Array<bool> seen;
  const base::Array<bool> hidden;
  while (s->world->tick <= release + reveal + 10) {
    seen.push(seenByEnemy(hider));
    hidden.push(view(s, A)->self->hidden);
    if (stepReleased(s, hider)) test::fail(base::cat("a second shot left at tick ", s->world->tick - 1));
  }
  test::equal(hider->coverId, 0, "it stayed in the patch");
  const double first = s->world->tick - seen.length();
  for (double i = 0; i < seen.length(); i++) {
    const double tick = first + i;
    const bool exposed = tick <= release + reveal;
    test::equal(seen[i], exposed, base::cat("tick ", tick, ": seen by the enemy ", exposed ? "during" : "after", " the reveal"));
    test::equal(hidden[i], !exposed, base::cat("tick ", tick, ": the own display flips for exactly the reveal time"));
  }
  test::ok(
      view(s, B)->entities.some([&](base::Ref<EntityView> e) { return e->kind == EntityViewKind::operative && e->team == ViewTeam::A; }) == false,
      "hidden again afterwards");
}

CL_TEST("concealment: a cast from cover shows the caster through its wind-up and the reveal time; the Uplink does not") {
  const auto s = scene(base::make<SceneOptions>({.uplink = true}));
  const auto hider = operative(s, A);
  place(s, hider, 40, 24);
  place(s, operative(s, B), 36, 20.5);
  equip(s, A, {active("rush", {base::JsonObject{{"block", "mob.haste"}, {"pct", 0.2}, {"seconds", 3}}}, {{"castTime", 0.5}})});
  place(s, hider, 40, 24);
  test::equal(view(s, A)->self->hidden, true);
  const double start = s->world->tick;
  test::equal(cast(s, A, "rush")->reason, base::none);
  test::equal(seenByEnemy(hider), true, "seen from the cast on");
  test::ok(hider->exposedUntil >= start + 15 + s->ctx->rules->revealAfterActTicks - 4,
           base::cat("exposed through the wind-up and after (", hider->exposedUntil - start, ")"));
  run(s, hider->exposedUntil - s->world->tick + 1);
  test::equal(exposedByAct(s->world, hider), false);
  test::equal(view(s, A)->self->hidden, true, "hidden again in the patch");
  // Recalling from cover gives nothing away.
  const double before = hider->exposedUntil;
  test::equal(cast(s, A, "uplink")->reason, base::none);
  test::equal(hider->exposedUntil, before);
  run(s, 3);
  test::equal(view(s, A)->self->hidden, true, "the Uplink's channel keeps the figure hidden");
}

CL_TEST("concealment: allies see the flag on a hidden ally, the enemy's views never carry it") {
  const auto s = scene();
  const auto hider = operative(s, 0);
  place(s, hider, 40, 24);
  place(s, operative(s, 1), 34, 20);
  place(s, operative(s, 2), 70, 20);
  place(s, operative(s, 3), 72, 22);
  const auto ally = view(s, 1)->entities.find([&](base::Ref<EntityView> e) { return e->kind == EntityViewKind::operative && e->seat == 0; });
  test::equal(ally ? base::Opt<bool>((*ally)->hidden) : base::none, true, "the ally sees the hidden ally as hidden");
  test::equal(view(s, 1)->self->hidden, false, "the ally on the open lane is not");
  for (const auto& seat : base::Array<double>{2, 3}) {
    const auto entities = view(s, seat)->entities;
    for (const auto& e : entities)
      if (e->team == ViewTeam::A) test::equal(e->hidden, false);
  }
}

CL_TEST("concealment: stealth hides away from any cover, and the stealth cast itself does not count as exposed") {
  const auto s = scene();
  const auto hider = operative(s, A);
  place(s, hider, 30, 20);
  place(s, operative(s, B), 60, 20);
  equip(s, A, {active("cloak", {base::JsonObject{{"block", "vis.stealth"}, {"seconds", 6}}})});
  place(s, hider, 30, 20);
  test::equal(view(s, A)->self->hidden, false, "on the open lane");
  test::equal(cast(s, A, "cloak")->reason, base::none);
  run(s, 1);
  test::ok(hider->stealth > 0);
  test::equal(view(s, A)->self->hidden, true, "stealthed, and no enemy sees it");
}

CL_TEST("concealment, scripted on Backstreet: walking in and out of brush with an enemy near and far, then an attack from it") {
  const auto s = scene(base::make<SceneOptions>({.map = loadMap("backstreet"), .teamSize = 1}));
  const auto me = operative(s, 0);
  const auto foe = operative(s, 1);
  const auto patch = s->ctx->map->cover[0];
  // The patch's upper half is wall on this map: the open half is the brush one walks into.
  const auto inBrush = base::make<Point>({.x = patch->x, .y = patch->y + 1.2});
  const auto outside = base::make<Point>({.x = patch->x + 2, .y = patch->y + patch->h / 2 + 2.5});
  const auto stopped = [&](base::Ref<Entity> e) {
    return e->pathIdx >= e->path.length();
  };
  place(s, me, patch->x, 42);
  place(s, foe, patch->x + 40, 42);
  const auto walk = [&](double seat, double x, double y, base::Fn<bool()> until) {
    test::ok(send(s, seat, base::make<CommandMove>({.x = x, .y = y})));
    runUntilApplied(s);
    for (double i = 0; i < 30 * 8 && !until(); i++) run(s, 1);
    test::ok(until(), base::cat("seat ", seat, " reached (", x, ", ", y, ")"));
  };
  const auto enemySeesMe = [&] {
    return view(s, 1)->entities.some([&](base::Ref<EntityView> e) { return e->kind == EntityViewKind::operative && e->team == ViewTeam::A; });
  };
  const auto iAmHidden = [&] {
    return view(s, 0)->self->hidden;
  };

  test::equal(iAmHidden(), false, "on the lane");
  walk(0, inBrush->x, inBrush->y, [&] { return me->coverId == patch->id && stopped(me); });
  test::deepEqual(base::Array<bool>{iAmHidden(), enemySeesMe()}, base::Array<bool>{true, false}, "in the brush, the enemy far away");
  // The enemy comes near, on the lane beside the brush.
  walk(1, outside->x, outside->y, [&] { return foe->coverId == -1 && stopped(foe); });
  test::ok(base::inexact::hypot(foe->x - me->x, foe->y - me->y) < foe->vision, "the enemy is within its vision range");
  test::deepEqual(base::Array<bool>{iAmHidden(), enemySeesMe()}, base::Array<bool>{true, false}, "in the brush, the enemy near outside");
  // The enemy steps into the brush.
  walk(1, patch->x + 2.5, inBrush->y, [&] { return foe->coverId == patch->id; });
  run(s, 1);
  test::deepEqual(base::Array<bool>{iAmHidden(), enemySeesMe()}, base::Array<bool>{false, true}, "an enemy inside the brush sees me, and I am told");
  // It steps out again.
  walk(1, outside->x, outside->y, [&] { return foe->coverId == -1 && stopped(foe); });
  run(s, 1);
  test::deepEqual(base::Array<bool>{iAmHidden(), enemySeesMe()}, base::Array<bool>{true, false}, "hidden again");
  // I attack it from the brush: visible for the reveal time, the display with it; then hidden again.
  foe->maxHp = foe->hp = 100000;
  test::ok(send(s, 0, base::make<CommandAttack>({.target = aliasFor(s, 0, foe)})));
  runUntilApplied(s);
  double release = -1;
  for (double i = 0; i < 60 && release < 0; i++)
    if (stepReleased(s, me)) release = s->world->tick - 1;
  test::ok(release >= 0, "the attack left");
  test::ok(send(s, 0, base::make<CommandStop>({})));
  runUntilApplied(s);
  test::equal(me->coverId, patch->id, "still in the brush");
  test::deepEqual(base::Array<bool>{iAmHidden(), enemySeesMe()}, base::Array<bool>{false, true}, "seen after the attack");
  run(s, release + s->ctx->rules->revealAfterActTicks - s->world->tick);
  test::deepEqual(base::Array<bool>{iAmHidden(), enemySeesMe()}, base::Array<bool>{false, true}, "still seen on the last tick of the reveal");
  run(s, 1);
  test::deepEqual(base::Array<bool>{iAmHidden(), enemySeesMe()}, base::Array<bool>{true, false}, "hidden again when the reveal is over");
  // Out of the brush: seen, and not hidden.
  walk(0, patch->x, 42, [&] { return me->coverId == -1; });
  test::deepEqual(base::Array<bool>{iAmHidden(), enemySeesMe()}, base::Array<bool>{false, true}, "on the lane again");
}

}  // namespace cl::sim
