// A rule of attack mode: who is in attack mode, from clicking actively for example, and simply
// does nothing keeps attacking. After an attack order the Operative stays in attack mode until the
// player orders something else: when its target is gone it takes the next enemy in range by the attack-move rule.
// The client's click sends the attack with `keep`; a script's plain attack still ends with its target.
#include "base/base.h"
#include "base/inexact.h"
#include "base/test.h"
#include "sim/systems/commands.h"
#include "sim/systems/drones.h"
#include "sim/types.h"
#include "tests/sim/helpers.h"
#include "tests/sim/programs.h"

namespace cl::sim {

static base::Ref<Entity> drone(base::Ref<Scene> s, double x, double y, double hp);
static void keepAttack(base::Ref<Scene> s, base::Ref<Entity> target);
static void untilDead(base::Ref<Scene> s, base::Ref<Entity> e);

static base::Ref<Entity> drone(base::Ref<Scene> s, double x, double y, double hp) {
  const auto d = createDrone(s->ctx, s->world, 1, 0, DroneType::melee, x, y);
  d->speed = 0;
  d->hp = hp;
  return d;
}

/** The click on an enemy: an attack order that keeps attacking. */
static void keepAttack(base::Ref<Scene> s, base::Ref<Entity> target) {
  test::ok(send(s, A, base::make<CommandAttack>({.target = aliasFor(s, A, target), .keep = true})));
  runUntilApplied(s);
}

/** Runs until `e` is dead (at most three seconds). */
static void untilDead(base::Ref<Scene> s, base::Ref<Entity> e) {
  for (double i = 0; i < 90 && e->alive; i++) run(s, 1);
  test::equal(e->alive, false);
  run(s, 1);
}

CL_TEST("attack mode: when the clicked target dies the Operative takes the nearest enemy in range, units before structures") {
  const auto s = scene();
  const auto me = operative(s, A);
  place(s, me, 45, 20);
  const auto first = drone(s, 48, 20, 1);
  const auto near = drone(s, 43.5, 21, 1);
  const auto far = drone(s, 40.5, 20, 1);
  const auto node = structure(s, "B.mid.outer");
  run(s, 1);
  keepAttack(s, first);
  untilDead(s, first);
  test::equal(me->order, ORDER_ATTACK);
  test::equal(me->targetId, near->id, "the nearest enemy in range comes next");
  untilDead(s, near);
  test::equal(me->targetId, far->id, "then the next unit, before the Node in range");
  untilDead(s, far);
  test::equal(me->targetId, node->id, "the Node once no unit is left");
}

CL_TEST("attack mode: with nothing in range it stands and takes the next enemy that comes into range; move and stop end it") {
  const auto s = scene();
  const auto me = operative(s, A);
  place(s, me, 36, 20);
  const auto only = drone(s, 39, 20, 1);
  run(s, 1);
  keepAttack(s, only);
  untilDead(s, only);
  test::equal(me->order, ORDER_NONE);
  test::equal(me->amActive, true, "still in attack mode");
  run(s, 60);
  test::ok(base::inexact::hypot(me->x - 36, me->y - 20) < 0.01, "standing where it was");
  const auto next = drone(s, 33, 20, 1000);
  run(s, 10);
  test::equal(me->order, ORDER_ATTACK);
  test::equal(me->targetId, next->id, "the enemy that came into range is attacked");

  test::ok(send(s, A, base::make<CommandMove>({.x = 30, .y = 21})));
  runUntilApplied(s);
  test::equal(me->order, ORDER_MOVE);
  test::equal(me->amActive, false, "a move ends attack mode");
  keepAttack(s, next);
  test::ok(send(s, A, base::make<CommandStop>({})));
  runUntilApplied(s);
  test::equal(me->order, ORDER_NONE);
  test::equal(me->amActive, false, "so does stop");
  run(s, 30);
  test::equal(me->targetId, 0, "and nothing is taken up again");
}

CL_TEST("attack mode: an attack without keep (a script's) ends with its target") {
  const auto s = scene();
  const auto me = operative(s, A);
  place(s, me, 45, 20);
  const auto first = drone(s, 48, 20, 1);
  drone(s, 43.5, 21, 1000);
  run(s, 1);
  orderAttack(s, A, first);
  untilDead(s, first);
  test::equal(me->order, ORDER_NONE);
  test::equal(me->amActive, false);
  run(s, 30);
  test::equal(me->targetId, 0, "the other Drone in range is left alone");
}

}  // namespace cl::sim
