// Standing guard (an Operative that merely stands attacks by itself, also after an attack of its own, and only the
// stop key ends that). An Operative without an order
// attacks enemies in attack range by itself and answers whoever damages it, tied to its place by a leash; `stop`
// makes it hold until the next move or attack order. The rule is at the head of systems/orders.ts, its numbers in
// content/balance.json (`operative.guard`). Staged scenes switch the guard off (helpers.ts); these switch it on.
#include "base/base.h"
#include "base/inexact.h"
#include "base/test.h"
#include "sim/systems/commands.h"
#include "sim/systems/drones.h"
#include "sim/types.h"
#include "tests/sim/helpers.h"
#include "tests/sim/programs.h"

namespace cl::sim {

namespace {
struct Guarded {
  base::Ref<Scene> s;
  base::Ref<Entity> me;
  base::Ref<Entity> foe;
};
CL_FIELDS(Guarded, s, me, foe);
}  // namespace

static base::Ref<BalanceDataOperativeGuard> GUARD();
static base::Ref<Guarded> guarded(bool uplink = false);
static base::Ref<Entity> drone(base::Ref<Scene> s, double x, double y, double hp = 1000);
static void stop(base::Ref<Scene> s, double seat);
static double fromPlace(base::Ref<Entity> me);

static base::Ref<BalanceDataOperativeGuard> GUARD() {
  static thread_local const auto value = *loadBalance()->operative->guard;
  return value;
}

/** A scene with the guard on. Seat A stands at (36, 20) on the lane; every other Operative holds, as after `stop`. */
static base::Ref<Guarded> guarded(bool uplink) {
  const auto s = scene(base::make<SceneOptions>({.uplink = uplink, .guard = true}));
  for (const auto& p : s->world->players)
    if (p->seat != A) operative(s, p->seat)->hold = true;
  const auto me = operative(s, A);
  place(s, me, 36, 20);
  return base::make<Guarded>({.s = s, .me = me, .foe = operative(s, B)});
}

/** An enemy Drone that stands still and deals no damage: a target, not an actor. */
static base::Ref<Entity> drone(base::Ref<Scene> s, double x, double y, double hp) {
  const auto d = createDrone(s->ctx, s->world, 1, 0, DroneType::melee, x, y);
  d->speed = 0;
  d->atkDamage = 0;
  d->hp = hp;
  place(s, d, x, y);
  return d;
}

static void stop(base::Ref<Scene> s, double seat) {
  test::ok(send(s, seat, base::make<CommandStop>({})));
  runUntilApplied(s);
}

static double fromPlace(base::Ref<Entity> me) {
  return base::inexact::hypot(me->x - 36, me->y - 20);
}

CL_TEST("guard: the shipped numbers are a leash of 5 m, 3 s of answering and a pause of 2 s after a gap closer") {
  test::deepEqual(base::Array<double>{GUARD()->leash, GUARD()->answerSeconds, GUARD()->pauseSeconds}, base::Array<double>{5, 3, 2});
  const auto s = guarded()->s;
  const auto g = s->ctx->rules->guard;
  test::deepEqual(base::Array<double>{g->leash, g->answerTicks, g->pauseTicks}, base::Array<double>{5, 90, 60});
  test::equal(scene()->ctx->rules->guard->leash, 0, "staged scenes have no guard");
}

CL_TEST("guard: an Operative without an order attacks the enemy in attack range, the nearest unit first, a structure last") {
  const auto u = guarded();
  const auto s = u->s;
  const auto me = u->me;
  place(s, me, 45, 20);
  const auto near = drone(s, 43.5, 21, 1);
  const auto far = drone(s, 40.5, 20, 1);
  const auto node = structure(s, "B.mid.outer");
  const auto beyond = drone(s, 37, 20);
  run(s, 2);
  test::equal(me->order, ORDER_ATTACK);
  test::equal(me->targetId, near->id, "the nearest unit in range");
  test::equal(me->selfTarget, true);
  for (double i = 0; i < 90 && near->alive; i++) run(s, 1);
  run(s, 2);
  test::equal(me->targetId, far->id, "then the next unit, before the Node in range");
  for (double i = 0; i < 90 && far->alive; i++) run(s, 1);
  run(s, 2);
  test::equal(me->targetId, node->id, "the Node once no unit is left in range");
  test::ok(base::inexact::hypot(me->x - 45, me->y - 20) < 0.01, "and it did not walk at the Drone out of range");
  test::equal(beyond->hp, 1000);
}

CL_TEST("guard: with the guard off an Operative without an order does nothing") {
  const auto s = scene();
  const auto me = operative(s, A);
  place(s, me, 36, 20);
  const auto d = drone(s, 39, 20);
  hit(s, me, 5, operative(s, B));
  run(s, 60);
  test::equal(me->order, ORDER_NONE);
  test::equal(d->hp, 1000);
}

CL_TEST("guard: it answers an attacker from outside its attack range and walks at it, but only as far as the leash") {
  const auto u = guarded();
  const auto s = u->s;
  const auto me = u->me;
  const auto foe = u->foe;
  foe->baseRegen = 0;
  foe->regen = 0;
  // 9 m away: out of attack range (6 m), within the leash's reach.
  place(s, foe, 45, 20);
  run(s, 30);
  test::equal(me->order, ORDER_NONE, "nobody in range, nobody attacked: it stands");
  hit(s, me, 5, foe);
  run(s, 2);
  test::equal(me->order, ORDER_ATTACK);
  test::equal(me->targetId, foe->id, "the attacker is answered");
  const double hp = foe->hp;
  run(s, 60);
  test::ok(foe->hp < hp, "it walked into range and attacks");
  test::ok(fromPlace(me) > 2 && fromPlace(me) < GUARD()->leash, base::cat("it went ", base::toFixed(fromPlace(me), 2), " m from its place"));

  // The attacker backs off beyond what the leash reaches: it is let go, and the Operative stays where it is.
  place(s, foe, 49, 20);
  run(s, 15);
  test::equal(me->order, ORDER_NONE, "let go");
  test::equal(me->targetId, 0);
  const double at = me->x;
  hit(s, me, 5, foe);
  run(s, 30);
  test::equal(me->order, ORDER_NONE, "an attacker out of the leash's reach is not answered");
  test::equal(me->x, at, "and it is led no further: the place is still where it first stood");

  // Hit after hit from the edge of the reach never takes it further than the leash.
  place(s, foe, 47.4, 20);
  double furthest = 0;
  for (double i = 0; i < 300; i++) {
    if (base::mod(i, 20) == 0) hit(s, me, 1, foe);
    run(s, 1);
    furthest = base::max(furthest, fromPlace(me));
  }
  test::equal(me->targetId, foe->id);
  test::ok(furthest <= GUARD()->leash, base::cat("furthest from its place: ", base::toFixed(furthest, 2), " m"));
}

CL_TEST("guard: the answer lasts 3 s after the last hit, and an attacker it cannot see is not answered") {
  const auto u = guarded();
  const auto s = u->s;
  const auto me = u->me;
  const auto foe = u->foe;
  place(s, foe, 45, 20);
  run(s, 2);
  hit(s, me, 5, foe);
  test::equal(me->aggroId, foe->id);
  test::equal(me->aggroUntil, s->world->tick + 90);
  // Held back for longer than the answer lasts: afterwards nothing is taken up.
  me->hold = true;
  run(s, 91);
  me->hold = false;
  run(s, 30);
  test::equal(me->order, ORDER_NONE, "the answer has run out");
  // Out of sight (16 m, vision is 14 m): no answer; the attack-move's rule of sight holds here too.
  place(s, foe, 52, 20);
  run(s, 2);
  hit(s, me, 5, foe);
  run(s, 10);
  test::equal(me->order, ORDER_NONE);
}

CL_TEST("guard: an enemy Operative that damages it comes before a unit it took by itself, never before a target the player named") {
  const auto u = guarded();
  const auto s = u->s;
  const auto me = u->me;
  const auto foe = u->foe;
  const auto d = drone(s, 39, 20);
  place(s, foe, 41, 22);
  run(s, 5);
  test::equal(me->targetId, d->id, "the nearest unit in range is the Drone");
  hit(s, me, 5, foe);
  run(s, 10);
  test::equal(me->targetId, foe->id, "the Operative that attacked it");
  test::equal(me->selfTarget, true);
  // A Drone's hit does not take the Operative's place while it is being answered.
  hit(s, me, 5, d);
  run(s, 2);
  test::equal(me->aggroId, foe->id);
  test::equal(me->targetId, foe->id);

  // The player names the Drone: now the attacker changes nothing.
  orderAttack(s, A, d);
  test::equal(me->selfTarget, false);
  hit(s, me, 5, foe);
  run(s, 30);
  test::equal(me->targetId, d->id, "a named target stays");
}

CL_TEST("guard: after stop it holds, attacked or not; a move or an attack order ends the hold") {
  const auto u = guarded();
  const auto s = u->s;
  const auto me = u->me;
  const auto foe = u->foe;
  const auto d = drone(s, 39, 20);
  place(s, foe, 41, 22);
  run(s, 5);
  test::equal(me->targetId, d->id);
  stop(s, A);
  test::equal(me->order, ORDER_NONE);
  test::equal(me->hold, true);
  const double hp = d->hp;
  hit(s, me, 5, foe);
  run(s, 90);
  test::equal(me->order, ORDER_NONE, "only S stops it, and S does");
  test::equal(me->targetId, 0);
  test::equal(d->hp, hp);

  // A move ends the hold: where the walk ends the guard begins again.
  test::ok(send(s, A, base::make<CommandMove>({.x = 36, .y = 21})));
  runUntilApplied(s);
  test::equal(me->hold, false);
  run(s, 30);
  test::equal(me->order, ORDER_ATTACK);
  test::equal(me->selfTarget, true);

  // So does an attack order: when its target is gone, the next one is taken on guard.
  stop(s, A);
  const auto weak = drone(s, 38, 18, 1);
  orderAttack(s, A, weak);
  test::equal(me->hold, false);
  for (double i = 0; i < 90 && weak->alive; i++) run(s, 1);
  test::equal(weak->alive, false);
  run(s, 3);
  test::equal(me->order, ORDER_ATTACK);
  test::equal(me->selfTarget, true, "the order ended with its target and the guard took the next");

  // A refused attack order leaves the hold as it was.
  stop(s, A);
  test::ok(send(s, A, base::make<CommandAttack>({.target = 99999})));
  runUntilApplied(s);
  test::equal(me->hold, true);
}

CL_TEST("guard: a walk is carried out without looking left or right; where it ends the Operative stands guard") {
  const auto u = guarded();
  const auto s = u->s;
  const auto me = u->me;
  place(s, me, 30, 23);
  const auto d = drone(s, 39, 20);
  test::ok(send(s, A, base::make<CommandMove>({.x = 44, .y = 23})));
  runUntilApplied(s);
  bool passed = false;
  for (double i = 0; i < 30 * 6 && me->order == ORDER_MOVE; i++) {
    run(s, 1);
    if (base::abs(me->x - 39) < 1) passed = true;
    if (me->order == ORDER_MOVE) test::equal(me->targetId, 0);
  }
  test::ok(passed, "it walked past the Drone");
  test::equal(d->hp, 1000, "and did not attack it on the way");
  test::ok(base::inexact::hypot(me->x - 44, me->y - 23) < 0.6, "it arrived");
  run(s, 3);
  test::equal(me->order, ORDER_ATTACK, "arrived, it takes the Drone in range");
  test::equal(me->targetId, d->id);
  test::equal(me->guardPlaced, true);
  test::ok(base::inexact::hypot(me->guardX - 44, me->guardY - 23) < 0.6, "its place is where the walk ended");
}

CL_TEST("guard: a target that leaves attack range is followed to the leash and no further; neutrals are left alone") {
  const auto u = guarded();
  const auto s = u->s;
  const auto me = u->me;
  const auto d = drone(s, 41, 20);
  run(s, 5);
  test::equal(me->targetId, d->id);
  // It steps away, still within what the leash reaches (5 + 6 + its radius from the place).
  place(s, d, 45, 20);
  run(s, 40);
  test::equal(me->targetId, d->id);
  test::ok(fromPlace(me) > 1, "it followed");
  // And beyond that.
  place(s, d, 49, 20);
  run(s, 40);
  test::equal(me->order, ORDER_NONE, "let go");
  test::ok(fromPlace(me) < GUARD()->leash);
  test::equal(me->guardPlaced, true);
  test::ok(base::inexact::hypot(me->guardX - 36, me->guardY - 20) < 0.01, "the place has not moved");
  d->removed = true;

  // A neutral in range is not woken; one that damaged the Operative is answered.
  const auto n = createDrone(s->ctx, s->world, 1, 0, DroneType::melee, me->x + 3, me->y);
  n->kind = EntityKind::neutral;
  n->team = 2;
  n->speed = 0;
  n->atkDamage = 0;
  place(s, n, me->x + 3, me->y);
  run(s, 30);
  test::equal(me->order, ORDER_NONE);
  hit(s, me, 5, n, DamageType::override_, SourceKind::neutral);
  run(s, 3);
  test::equal(me->targetId, n->id);
}

CL_TEST("guard: nothing is taken while the Uplink is channelled or while the Operative is hidden") {
  const auto u = guarded(true);
  const auto s = u->s;
  const auto me = u->me;
  stop(s, A);
  recharge(s, A);
  test::equal(cast(s, A, "uplink")->reason, base::none);
  test::equal(s->world->players[A]->channel != base::none, true);
  const auto d = drone(s, 39, 20);
  // A cast does not end the hold; this is about the channel, so the hold is taken off by hand.
  me->hold = false;
  run(s, 60);
  test::equal(s->world->players[A]->channel != base::none, true, "still channelling");
  test::equal(me->order, ORDER_NONE);
  test::equal(d->hp, 1000);

  const auto h = guarded();
  const auto d2 = drone(h->s, 39, 20);
  h->me->stealth = 2;
  run(h->s, 30);
  test::equal(h->me->order, ORDER_NONE, "an attack would uncover it");
  h->me->stealth = 0;
  run(h->s, 3);
  test::equal(h->me->targetId, d2->id);
}

CL_TEST("guard: after a gap closer of its own it does not turn round for 2 s; then it is defended like anybody standing") {
  const auto u = guarded();
  const auto s = u->s;
  const auto me = u->me;
  const auto foe = u->foe;
  equip(s, A, {active("dash", {base::JsonObject{{"block", "mob.dash"}, {"distance", 4}, {"speed", 30}, {"toward", "aim"}}})});
  place(s, foe, 41, 20);
  run(s, 5);
  test::equal(me->targetId, foe->id, "on guard it attacks the Operative in range");
  hit(s, me, 5, foe);
  // It dashes away, 4 m to the left; the enemy is 9 m away then.
  test::equal(cast(s, A, "dash", base::make<CastOptions>({.x = 20, .y = 20}))->reason, base::none);
  test::equal(me->order, ORDER_NONE, "the dash ended the attack");
  test::equal(me->aggroId, 0, "and who damaged it before is forgotten");
  run(s, 30);
  test::ok(me->x < 32.5, "it landed");
  test::equal(me->order, ORDER_NONE, "it does not turn round where it lands");
  // A hit within the pause is not noted: the pause runs out and it still stands.
  hit(s, me, 5, foe);
  test::equal(me->aggroId, 0);
  run(s, 60);
  test::equal(me->order, ORDER_NONE, "a shot that was on its way when it fled does not bring it back");
  // Still attacked after the pause, and no order from the player: it defends itself.
  hit(s, me, 5, foe);
  run(s, 3);
  test::equal(me->order, ORDER_ATTACK);
  test::equal(me->targetId, foe->id);
  test::ok(base::inexact::hypot(me->guardX - 32, me->guardY - 20) < 0.6, "its place is where it landed");
}

CL_TEST("guard: attack mode answers an attacker too, and still walks on to its point") {
  const auto u = guarded();
  const auto s = u->s;
  const auto me = u->me;
  const auto foe = u->foe;
  const auto first = drone(s, 39, 20, 1);
  test::ok(send(s, A, base::make<CommandAttack>({.target = aliasFor(s, A, first), .keep = true})));
  runUntilApplied(s);
  for (double i = 0; i < 90 && first->alive; i++) run(s, 1);
  run(s, 2);
  test::equal(me->amActive, true, "attack mode, standing");
  test::equal(me->order, ORDER_NONE);
  place(s, foe, 45, 20);
  run(s, 2);
  hit(s, me, 5, foe);
  run(s, 3);
  test::equal(me->order, ORDER_ATTACK);
  test::equal(me->targetId, foe->id);
  // The attacker is out of sight: it walks back to its point, as attack mode always did.
  run(s, 30);
  place(s, foe, 72, 20);
  run(s, 90);
  test::equal(me->amActive, true);
  test::ok(fromPlace(me) < 0.6, "back at its point");
}

}  // namespace cl::sim
