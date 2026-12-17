// What the M2/M3 merge added to the rules core for the browser client: attack-move as a command with the target
// choice in the core, private last-hit and deny feedback, the own route in the own view, the team's vision radii
// in the view (so that a client draws exactly the fog the core computes), and stack names that follow the
// visibility of their owner.
#include <string>

#include "base/inexact.h"
#include "base/test.h"
#include "sim/systems/drones.h"
#include "sim/systems/hashState.h"
#include "sim/systems/vision.h"
#include "sim/types.h"
#include "sim/world/grid.h"
#include "tests/sim/helpers.h"
#include "tests/sim/programs.h"

namespace cl::sim {

static double alias(base::Ref<Scene> s, double seat, base::Ref<Entity> e);

static double alias(base::Ref<Scene> s, double seat, base::Ref<Entity> e) {
  return aliasFor(s, seat, e);
}

CL_TEST("attackMove: walks to the point, takes the enemy that comes into range, walks on after it died, stands at the point in attack mode") {
  const auto s = scene();
  const auto me = operative(s, A);
  place(s, me, 26, 20);
  place(s, operative(s, B), 74, 22);
  const auto drone = createDrone(s->ctx, s->world, 1, 0, DroneType::melee, 36, 20);
  drone->speed = 0;
  run(s, 1);
  // The point lies just outside the reach of team B's outer Node at (50, 20), which would otherwise be taken next.
  test::ok(send(s, A, base::make<CommandAttackMove>({.x = 42, .y = 20})));
  runUntilApplied(s);
  test::equal(me->amActive, true);
  const auto attackMove = view(s, A)->self->attackMove;
  test::equal(attackMove ? base::Opt<double>(attackMove->x) : base::none, 42);
  test::ok(view(s, A)->self->route.length() >= 2, "the own route is in the own view");
  bool attacked = false;
  for (double i = 0; i < 30 * 8 && drone->alive; i++) {
    run(s, 1);
    if (me->targetId == drone->id) attacked = true;
  }
  test::ok(attacked, "the Drone was taken when it came into range");
  test::ok(!drone->alive, "and killed");
  run(s, 30 * 3);
  test::equal(me->amActive, true, "at its point it stays in attack mode");
  test::ok(base::inexact::hypot(me->x - 42, me->y - 20) < 1,
           base::cat("the Operative walked on to the point (", base::toFixed(me->x, 2), ", ", base::toFixed(me->y, 2), ")"));
  const auto pointX = view(s, A)->self->attackMove;
  const auto pointY = view(s, A)->self->attackMove;
  test::ok(base::inexact::hypot((pointX ? pointX->x : 0) - me->x, (pointY ? pointY->y : 0) - me->y) < 0.01, "where it stands");
  test::deepEqual(view(s, A)->self->route, base::Array<double>{});
}

CL_TEST("attackMove: at the click, the enemy in range nearest to the point; units before structures; never own Drones") {
  const auto s = scene();
  const auto me = operative(s, A);
  place(s, me, 44, 20);
  place(s, operative(s, B), 74, 22);
  const auto own = createDrone(s->ctx, s->world, 0, 0, DroneType::melee, 45, 20);
  const auto near = createDrone(s->ctx, s->world, 1, 0, DroneType::melee, 48, 21);
  const auto far = createDrone(s->ctx, s->world, 1, 0, DroneType::ranged, 47, 18);
  for (const auto& d : base::Array<base::Ref<Entity>>{own, near, far}) d->speed = 0;
  run(s, 1);
  test::ok(send(s, A, base::make<CommandAttackMove>({.x = 49, .y = 22})));
  runUntilApplied(s);
  test::equal(me->targetId, near->id, "nearest to the clicked point");
  test::ok(send(s, A, base::make<CommandAttackMove>({.x = 46, .y = 17})));
  runUntilApplied(s);
  test::equal(me->targetId, far->id);
  // With only a structure in range, the structure is taken.
  const auto t = scene();
  const auto o = operative(t, A);
  place(t, o, 44, 20);
  place(t, operative(t, B), 74, 22);
  run(t, 1);
  test::ok(send(t, A, base::make<CommandAttackMove>({.x = 51, .y = 20})));
  runUntilApplied(t);
  const auto outer = *t->world->structures.find([&](base::Ref<Entity> x) { return x->subtype == "outer" && x->team == 1; });
  test::equal(o->targetId, outer->id, "the outer Node, as nothing else is in range");
  test::equal(o->amActive, true);
}

CL_TEST("attackMove: a named target first; a refused target is reported and the attack-move goes on; move and stop end it") {
  const auto s = scene();
  const auto me = operative(s, A);
  place(s, me, 40, 20);
  place(s, operative(s, B), 74, 22);
  const auto a = createDrone(s->ctx, s->world, 1, 0, DroneType::melee, 44, 20);
  const auto b = createDrone(s->ctx, s->world, 1, 0, DroneType::melee, 42, 21);
  for (const auto& d : base::Array<base::Ref<Entity>>{a, b}) d->speed = 0;
  run(s, 1);
  test::ok(send(s, A, base::make<CommandAttackMove>({.x = 50, .y = 20, .target = alias(s, A, a)})));
  runUntilApplied(s);
  test::equal(me->targetId, a->id, "the named Drone, though another is nearer");
  // An own Drone named as the target is refused (deny stays an explicit attack); the attack-move goes on.
  const auto own = createDrone(s->ctx, s->world, 0, 0, DroneType::melee, 41, 19);
  own->speed = 0;
  run(s, 1);
  test::ok(send(s, A, base::make<CommandAttackMove>({.x = 50, .y = 20, .target = alias(s, A, own)})));
  runUntilApplied(s);
  const auto refused = privateEvents(s, A, "rejected");
  test::equal(refused.length(), 1);
  test::equal(refused[0]["command"], "attackMove");
  test::equal(me->amActive, true);
  test::ok(me->targetId == a->id || me->targetId == b->id, "an enemy in range was taken instead");
  test::ok(send(s, A, base::make<CommandMove>({.x = 30, .y = 20})));
  runUntilApplied(s);
  test::equal(me->amActive, false, "a move ends the attack-move");
  test::ok(send(s, A, base::make<CommandAttackMove>({.x = 50, .y = 20})));
  runUntilApplied(s);
  test::ok(send(s, A, base::make<CommandStop>({})));
  runUntilApplied(s);
  test::equal(me->amActive, false, "so does stop");
}

CL_TEST("attackMove: the same commands give the same state hashes") {
  const auto play = [&]() {
    const auto s = scene(base::make<SceneOptions>({.waves = true}));
    const base::Array<std::string> hashes;
    for (double w = 0; w < 400; w++) {
      if (w == 5) send(s, A, base::make<CommandAttackMove>({.x = 60, .y = 20}));
      if (w == 7) send(s, B, base::make<CommandAttackMove>({.x = 20, .y = 20}));
      run(s, s->ctx->windowTicks);
      hashes.push(hashWorld(s->world));
    }
    return hashes;
  };
  const auto x = play();
  test::deepEqual(play(), x);
}

CL_TEST("lastHit: the killing blow on an enemy Drone tells its player which unit and how many Credits; a deny tells the denier") {
  const auto s = scene();
  const auto me = operative(s, A);
  place(s, me, 40, 20);
  place(s, operative(s, B), 74, 22);
  const auto enemy = createDrone(s->ctx, s->world, 1, 0, DroneType::melee, 44, 20);
  enemy->speed = 0;
  enemy->hp = 1;
  run(s, 1);
  test::ok(send(s, A, base::make<CommandAttack>({.target = alias(s, A, enemy)})));
  base::Opt<base::Record<base::Json>> ev;
  for (double i = 0; i < 60 && !ev.has(); i++) {
    run(s, 1);
    ev = privateEvents(s, A, "lastHit").get(0);
  }
  test::ok(ev, "a private lastHit event");
  test::equal((*ev)["target"], enemy->alias[0]);
  test::equal((*ev)["denied"], false);
  test::equal((*ev)["credits"], enemy->reward);
  test::equal((*ev)["kind"], "drone");
  test::equal(privateEvents(s, B, "lastHit").length(), 0, "nobody else is told");
  test::ok(!s->world->teamEvents[1].some([&](ViewEvent e) { return CL_GET(e, type) == ViewEventTag::lastHit; }));

  const auto own = createDrone(s->ctx, s->world, 0, 0, DroneType::melee, 42, 21);
  own->speed = 0;
  own->hp = 1;
  run(s, 1);
  test::ok(send(s, A, base::make<CommandAttack>({.target = alias(s, A, own), .allowOwn = true})));
  base::Opt<base::Record<base::Json>> deny;
  for (double i = 0; i < 60 && !deny.has(); i++) {
    run(s, 1);
    deny = privateEvents(s, A, "lastHit").get(0);
  }
  test::ok(deny, "the denier gets feedback");
  test::equal((*deny)["denied"], true);
  test::equal((*deny)["credits"], 0, "a deny pays the denier nothing");
  test::equal((*deny)["target"], own->alias[0]);
}

namespace {
struct Source {
  double x;
  double y;
  double r;
  double cover;
};
CL_FIELDS(Source, x, y, r, cover);
}  // namespace

CL_TEST("vision in the view: the fog computed from the view by the core's rule matches what the core sees, unit by unit") {
  // District at a moment with Drones on the lanes and Operatives spread out, cover included.
  const auto s = scene(base::make<SceneOptions>({.map = loadMap("district"), .teamSize = 4, .waves = true}));
  run(s, 30 * 40);
  const base::Array<base::Array<double>> spots{{60, 40}, {100, 30}, {118, 75}, {140, 110}};
  for (double seat = 0; seat < 4; seat++) place(s, operative(s, seat), spots[seat][0], spots[seat][1]);
  run(s, 3);
  const auto grid = s->ctx->grid;
  for (const auto& seat : base::Array<double>{0, 4}) {
    const auto v = view(s, seat);
    const base::Array<base::Ref<Source>> sources;
    for (const auto& e : v->entities) {
      if (e->vision > 0)
        sources.push(base::make<Source>({.x = e->x, .y = e->y, .r = e->vision, .cover = visionCover(grid, base::str(e->kind), true, e->x, e->y)}));
    }
    for (const auto& st : v->structures) {
      if (st->vision > 0) sources.push(base::make<Source>({.x = st->x, .y = st->y, .r = st->vision, .cover = -1}));
    }
    test::ok(sources.length() > 10, base::cat("seat ", seat, ": ", sources.length(), " vision sources in the view"));
    test::ok(v->entities.every([&](base::Ref<EntityView> e) { return base::str(e->team) == base::str(v->team) || e->vision == 0; }),
             "only own units carry a vision radius");
    const auto team = s->world->players[seat]->team;
    double checked = 0;
    for (const auto& e : s->world->entities) {
      if (!e->alive || e->removed || e->team == team || e->kind == EntityKind::structure || e->kind == EntityKind::zone || e->revealed != 0) continue;
      const auto cover = visionCover(grid, base::str(e->kind), e->alive, e->x, e->y);
      const bool fromView =
          sources.some([&](base::Ref<Source> src) { return sourceSees(grid, src->x, src->y, src->r, src->cover, e->x, e->y, cover); });
      test::equal(fromView, base::bitAnd(e->seenBy, base::shl(1, team)) != 0,
                  base::cat("seat ", seat, ": ", base::str(e->kind), " ", e->id, " at (", base::toFixed(e->x, 1), ", ", base::toFixed(e->y, 1), ")"));
      checked++;
    }
    test::ok(checked > 10, base::cat("checked ", checked, " units"));
  }
  // The cover rule is part of it: a cell in a cover patch is seen only from inside.
  double cx = -1;
  double cy = -1;
  for (double y = 0.25; y < grid->height && cx < 0; y += 0.5) {
    for (double x = 0.25; x < grid->width && cx < 0; x += 0.5) {
      if (coverAt(grid, x, y) >= 0) {
        cx = x;
        cy = y;
      }
    }
  }
  test::ok(cx >= 0, "District has cover");
  const auto patch = coverAt(grid, cx, cy);
  test::equal(sourceSees(grid, cx, cy, 14, patch, cx, cy, patch), true, "seen from inside the patch");
  test::equal(sourceSees(grid, cx, cy, 14, -1, cx, cy, patch), false, "not from outside");
}

CL_TEST("information: a stack's name is shown only with its owner (or to the owner's team)") {
  const auto MARK = active(
      "mark",
      {base::JsonObject{
          {"block", "del.line"},
          {"range", 30},
          {"width", 1.5},
          {"speed", 40},
          {"onHit", base::JsonArray{base::JsonObject{
                        {"block", "stk.stack"}, {"key", "brand"}, {"on", "target"}, {"op", "add"}, {"add", 1}, {"max", 5}, {"seconds", 20}}}}}});
  const auto s = duel(10);
  equip(s, B, {MARK});
  cast(s, B, "mark", base::make<CastOptions>({.x = 36, .y = 17}), 20);
  const auto victim = operative(s, A);
  const auto own = view(s, A)->self->effects.find([&](base::Ref<EffectView> f) { return f->kind == "stack"; });
  test::ok(own, "the stack sits on the Operative of seat 0");
  test::equal(own->name, "brand", "while its owner is seen");
  const auto entity = view(s, B)->entities.find([&](base::Ref<EntityView> e) { return e->id == alias(s, B, victim); });
  const auto stack = entity ? entity->effects.find([&](base::Ref<EffectView> f) { return f->kind == "stack"; }) : base::none;
  test::equal(stack ? base::Opt<std::string>(stack->name) : base::none, "brand", "the owner's team knows it");
  // The owner walks into the fog; the stack stays and its name goes.
  place(s, operative(s, B), 74, 22);
  run(s, 1);
  test::equal(base::bitAnd(operative(s, B)->seenBy, 1), 0, "team A no longer sees the owner");
  const auto hidden = view(s, A)->self->effects.find([&](base::Ref<EffectView> f) { return f->kind == "stack"; });
  test::ok(hidden, "the stack is still shown");
  test::equal(hidden->name, "", "without the name that would identify the unseen owner");
}

}  // namespace cl::sim
