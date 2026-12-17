// Standing guard (the fault seen in play: an Operative that was attacked, even after attacking itself, did
// nothing; it should attack by itself when it merely stands, and only stop ends that). An Operative without an order
// attacks enemies in attack range by itself and answers whoever damages it, tied to its place by a leash; `stop`
// makes it hold until the next move or attack order. The rule is at the head of systems/orders.ts, its numbers in
// content/balance.json (`operative.guard`). Staged scenes switch the guard off (helpers.ts); these switch it on.
import assert from "node:assert/strict";
import { test } from "node:test";
import type { Entity } from "../src/index.ts";
import { createDrone, ORDER_ATTACK, ORDER_MOVE, ORDER_NONE } from "../src/index.ts";
import { aliasFor, hit, loadBalance, operative, orderAttack, place, run, runUntilApplied, scene, send, structure } from "./helpers.ts";
import type { Scene, SceneOptions } from "./helpers.ts";
import { A, B, active, cast, equip, recharge } from "./programs.ts";

const GUARD = loadBalance().operative.guard as { leash: number; answerSeconds: number; pauseSeconds: number };

/** A scene with the guard on. Seat A stands at (36, 20) on the lane; every other Operative holds, as after `stop`. */
function guarded(options: SceneOptions = {}): { s: Scene; me: Entity; foe: Entity } {
  const s = scene({ guard: true, ...options });
  for (const p of s.world.players) if (p.seat !== A) (operative(s, p.seat) as Entity).hold = true;
  const me = operative(s, A);
  place(s, me, 36, 20);
  return { s, me, foe: operative(s, B) };
}

/** An enemy Drone that stands still and deals no damage: a target, not an actor. */
function drone(s: Scene, x: number, y: number, hp = 1000): Entity {
  const d = createDrone(s.ctx, s.world, 1, 0, "melee", x, y);
  d.speed = 0;
  d.atkDamage = 0;
  d.hp = hp;
  place(s, d, x, y);
  return d;
}

function stop(s: Scene, seat: number): void {
  assert.ok(send(s, seat, { type: "stop" }));
  runUntilApplied(s);
}

const fromPlace = (me: Entity): number => Math.hypot(me.x - 36, me.y - 20);

test("guard: the shipped numbers are a leash of 5 m, 3 s of answering and a pause of 2 s after a gap closer", () => {
  assert.deepEqual([GUARD.leash, GUARD.answerSeconds, GUARD.pauseSeconds], [5, 3, 2]);
  const { s } = guarded();
  const g = s.ctx.rules.guard;
  assert.deepEqual([g.leash, g.answerTicks, g.pauseTicks], [5, 90, 60]);
  assert.equal(scene().ctx.rules.guard.leash, 0, "staged scenes have no guard");
});

test("guard: an Operative without an order attacks the enemy in attack range, the nearest unit first, a structure last", () => {
  const { s, me } = guarded();
  place(s, me, 45, 20);
  const near = drone(s, 43.5, 21, 1);
  const far = drone(s, 40.5, 20, 1);
  const node = structure(s, "B.mid.outer");
  const beyond = drone(s, 37, 20);
  run(s, 2);
  assert.equal(me.order, ORDER_ATTACK);
  assert.equal(me.targetId, near.id, "the nearest unit in range");
  assert.equal(me.selfTarget, true);
  for (let i = 0; i < 90 && near.alive; i++) run(s, 1);
  run(s, 2);
  assert.equal(me.targetId, far.id, "then the next unit, before the Node in range");
  for (let i = 0; i < 90 && far.alive; i++) run(s, 1);
  run(s, 2);
  assert.equal(me.targetId, node.id, "the Node once no unit is left in range");
  assert.ok(Math.hypot(me.x - 45, me.y - 20) < 0.01, "and it did not walk at the Drone out of range");
  assert.equal(beyond.hp, 1000);
});

test("guard: with the guard off an Operative without an order does nothing", () => {
  const s = scene();
  const me = operative(s, A);
  place(s, me, 36, 20);
  const d = drone(s, 39, 20);
  hit(s, me, 5, operative(s, B));
  run(s, 60);
  assert.equal(me.order, ORDER_NONE);
  assert.equal(d.hp, 1000);
});

test("guard: it answers an attacker from outside its attack range and walks at it, but only as far as the leash", () => {
  const { s, me, foe } = guarded();
  foe.baseRegen = 0;
  foe.regen = 0;
  // 9 m away: out of attack range (6 m), within the leash's reach.
  place(s, foe, 45, 20);
  run(s, 30);
  assert.equal(me.order, ORDER_NONE, "nobody in range, nobody attacked: it stands");
  hit(s, me, 5, foe);
  run(s, 2);
  assert.equal(me.order, ORDER_ATTACK);
  assert.equal(me.targetId, foe.id, "the attacker is answered");
  const hp = foe.hp;
  run(s, 60);
  assert.ok(foe.hp < hp, "it walked into range and attacks");
  assert.ok(fromPlace(me) > 2 && fromPlace(me) < GUARD.leash, `it went ${fromPlace(me).toFixed(2)} m from its place`);

  // The attacker backs off beyond what the leash reaches: it is let go, and the Operative stays where it is.
  place(s, foe, 49, 20);
  run(s, 15);
  assert.equal(me.order, ORDER_NONE, "let go");
  assert.equal(me.targetId, 0);
  const at = me.x;
  hit(s, me, 5, foe);
  run(s, 30);
  assert.equal(me.order, ORDER_NONE, "an attacker out of the leash's reach is not answered");
  assert.equal(me.x, at, "and it is led no further: the place is still where it first stood");

  // Hit after hit from the edge of the reach never takes it further than the leash.
  place(s, foe, 47.4, 20);
  let furthest = 0;
  for (let i = 0; i < 300; i++) {
    if (i % 20 === 0) hit(s, me, 1, foe);
    run(s, 1);
    furthest = Math.max(furthest, fromPlace(me));
  }
  assert.equal(me.targetId, foe.id);
  assert.ok(furthest <= GUARD.leash, `furthest from its place: ${furthest.toFixed(2)} m`);
});

test("guard: the answer lasts 3 s after the last hit, and an attacker it cannot see is not answered", () => {
  const { s, me, foe } = guarded();
  place(s, foe, 45, 20);
  run(s, 2);
  hit(s, me, 5, foe);
  assert.equal(me.aggroId, foe.id);
  assert.equal(me.aggroUntil, s.world.tick + 90);
  // Held back for longer than the answer lasts: afterwards nothing is taken up.
  me.hold = true;
  run(s, 91);
  me.hold = false;
  run(s, 30);
  assert.equal(me.order, ORDER_NONE, "the answer has run out");
  // Out of sight (16 m, vision is 14 m): no answer; the attack-move's rule of sight holds here too.
  place(s, foe, 52, 20);
  run(s, 2);
  hit(s, me, 5, foe);
  run(s, 10);
  assert.equal(me.order, ORDER_NONE);
});

test("guard: an enemy Operative that damages it comes before a unit it took by itself, never before a target the player named", () => {
  const { s, me, foe } = guarded();
  const d = drone(s, 39, 20);
  place(s, foe, 41, 22);
  run(s, 5);
  assert.equal(me.targetId, d.id, "the nearest unit in range is the Drone");
  hit(s, me, 5, foe);
  run(s, 10);
  assert.equal(me.targetId, foe.id, "the Operative that attacked it");
  assert.equal(me.selfTarget, true);
  // A Drone's hit does not take the Operative's place while it is being answered.
  hit(s, me, 5, d);
  run(s, 2);
  assert.equal(me.aggroId, foe.id);
  assert.equal(me.targetId, foe.id);

  // The player names the Drone: now the attacker changes nothing.
  orderAttack(s, A, d);
  assert.equal(me.selfTarget, false);
  hit(s, me, 5, foe);
  run(s, 30);
  assert.equal(me.targetId, d.id, "a named target stays");
});

test("guard: after stop it holds, attacked or not; a move or an attack order ends the hold", () => {
  const { s, me, foe } = guarded();
  const d = drone(s, 39, 20);
  place(s, foe, 41, 22);
  run(s, 5);
  assert.equal(me.targetId, d.id);
  stop(s, A);
  assert.equal(me.order, ORDER_NONE);
  assert.equal(me.hold, true);
  const hp = d.hp;
  hit(s, me, 5, foe);
  run(s, 90);
  assert.equal(me.order, ORDER_NONE, "only S stops it, and S does");
  assert.equal(me.targetId, 0);
  assert.equal(d.hp, hp);

  // A move ends the hold: where the walk ends the guard begins again.
  assert.ok(send(s, A, { type: "move", x: 36, y: 21 }));
  runUntilApplied(s);
  assert.equal(me.hold, false);
  run(s, 30);
  assert.equal(me.order, ORDER_ATTACK);
  assert.equal(me.selfTarget, true);

  // So does an attack order: when its target is gone, the next one is taken on guard.
  stop(s, A);
  const weak = drone(s, 38, 18, 1);
  orderAttack(s, A, weak);
  assert.equal(me.hold, false);
  for (let i = 0; i < 90 && weak.alive; i++) run(s, 1);
  assert.equal(weak.alive, false);
  run(s, 3);
  assert.equal(me.order, ORDER_ATTACK);
  assert.equal(me.selfTarget, true, "the order ended with its target and the guard took the next");

  // A refused attack order leaves the hold as it was.
  stop(s, A);
  assert.ok(send(s, A, { type: "attack", target: 99999 }));
  runUntilApplied(s);
  assert.equal(me.hold, true);
});

test("guard: a walk is carried out without looking left or right; where it ends the Operative stands guard", () => {
  const { s, me } = guarded();
  place(s, me, 30, 23);
  const d = drone(s, 39, 20);
  assert.ok(send(s, A, { type: "move", x: 44, y: 23 }));
  runUntilApplied(s);
  let passed = false;
  for (let i = 0; i < 30 * 6 && me.order === ORDER_MOVE; i++) {
    run(s, 1);
    if (Math.abs(me.x - 39) < 1) passed = true;
    if (me.order === ORDER_MOVE) assert.equal(me.targetId, 0);
  }
  assert.ok(passed, "it walked past the Drone");
  assert.equal(d.hp, 1000, "and did not attack it on the way");
  assert.ok(Math.hypot(me.x - 44, me.y - 23) < 0.6, "it arrived");
  run(s, 3);
  assert.equal(me.order, ORDER_ATTACK, "arrived, it takes the Drone in range");
  assert.equal(me.targetId, d.id);
  assert.equal(me.guardPlaced, true);
  assert.ok(Math.hypot(me.guardX - 44, me.guardY - 23) < 0.6, "its place is where the walk ended");
});

test("guard: a target that leaves attack range is followed to the leash and no further; neutrals are left alone", () => {
  const { s, me } = guarded();
  const d = drone(s, 41, 20);
  run(s, 5);
  assert.equal(me.targetId, d.id);
  // It steps away, still within what the leash reaches (5 + 6 + its radius from the place).
  place(s, d, 45, 20);
  run(s, 40);
  assert.equal(me.targetId, d.id);
  assert.ok(fromPlace(me) > 1, "it followed");
  // And beyond that.
  place(s, d, 49, 20);
  run(s, 40);
  assert.equal(me.order, ORDER_NONE, "let go");
  assert.ok(fromPlace(me) < GUARD.leash);
  assert.equal(me.guardPlaced, true);
  assert.ok(Math.hypot(me.guardX - 36, me.guardY - 20) < 0.01, "the place has not moved");
  d.removed = true;

  // A neutral in range is not woken; one that damaged the Operative is answered.
  const n = createDrone(s.ctx, s.world, 1, 0, "melee", me.x + 3, me.y);
  n.kind = "neutral";
  n.team = 2;
  n.speed = 0;
  n.atkDamage = 0;
  place(s, n, me.x + 3, me.y);
  run(s, 30);
  assert.equal(me.order, ORDER_NONE);
  hit(s, me, 5, n, "override", "neutral");
  run(s, 3);
  assert.equal(me.targetId, n.id);
});

test("guard: nothing is taken while the Uplink is channelled or while the Operative is hidden", () => {
  const { s, me } = guarded({ uplink: true });
  stop(s, A);
  recharge(s, A);
  assert.equal(cast(s, A, "uplink").reason, null);
  assert.equal(s.world.players[A].channel !== null, true);
  const d = drone(s, 39, 20);
  // A cast does not end the hold; this is about the channel, so the hold is taken off by hand.
  me.hold = false;
  run(s, 60);
  assert.equal(s.world.players[A].channel !== null, true, "still channelling");
  assert.equal(me.order, ORDER_NONE);
  assert.equal(d.hp, 1000);

  const h = guarded();
  const d2 = drone(h.s, 39, 20);
  h.me.stealth = 2;
  run(h.s, 30);
  assert.equal(h.me.order, ORDER_NONE, "an attack would uncover it");
  h.me.stealth = 0;
  run(h.s, 3);
  assert.equal(h.me.targetId, d2.id);
});

test("guard: after a gap closer of its own it does not turn round for 2 s; then it is defended like anybody standing", () => {
  const { s, me, foe } = guarded();
  equip(s, A, [active("dash", [{ block: "mob.dash", distance: 4, speed: 30, toward: "aim" }])]);
  place(s, foe, 41, 20);
  run(s, 5);
  assert.equal(me.targetId, foe.id, "on guard it attacks the Operative in range");
  hit(s, me, 5, foe);
  // It dashes away, 4 m to the left; the enemy is 9 m away then.
  assert.equal(cast(s, A, "dash", { x: 20, y: 20 }).reason, null);
  assert.equal(me.order, ORDER_NONE, "the dash ended the attack");
  assert.equal(me.aggroId, 0, "and who damaged it before is forgotten");
  run(s, 30);
  assert.ok(me.x < 32.5, "it landed");
  assert.equal(me.order, ORDER_NONE, "it does not turn round where it lands");
  // A hit within the pause is not noted: the pause runs out and it still stands.
  hit(s, me, 5, foe);
  assert.equal(me.aggroId, 0);
  run(s, 60);
  assert.equal(me.order, ORDER_NONE, "a shot that was on its way when it fled does not bring it back");
  // Still attacked after the pause, and no order from the player: it defends itself.
  hit(s, me, 5, foe);
  run(s, 3);
  assert.equal(me.order, ORDER_ATTACK);
  assert.equal(me.targetId, foe.id);
  assert.ok(Math.hypot(me.guardX - 32, me.guardY - 20) < 0.6, "its place is where it landed");
});

test("guard: attack mode answers an attacker too, and still walks on to its point", () => {
  const { s, me, foe } = guarded();
  const first = drone(s, 39, 20, 1);
  assert.ok(send(s, A, { type: "attack", target: aliasFor(s, A, first), keep: true }));
  runUntilApplied(s);
  for (let i = 0; i < 90 && first.alive; i++) run(s, 1);
  run(s, 2);
  assert.equal(me.amActive, true, "attack mode, standing");
  assert.equal(me.order, ORDER_NONE);
  place(s, foe, 45, 20);
  run(s, 2);
  hit(s, me, 5, foe);
  run(s, 3);
  assert.equal(me.order, ORDER_ATTACK);
  assert.equal(me.targetId, foe.id);
  // The attacker is out of sight: it walks back to its point, as attack mode always did.
  run(s, 30);
  place(s, foe, 72, 20);
  run(s, 90);
  assert.equal(me.amActive, true);
  assert.ok(fromPlace(me) < 0.6, "back at its point");
});
