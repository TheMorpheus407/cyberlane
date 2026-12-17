import assert from "node:assert/strict";
import { test } from "node:test";
import { AttackFlights } from "../src/game/vfxAttackFlight.ts";
import { finalApproaches } from "../src/game/vfxShotContacts.ts";

const attacker = { x: 0, y: 0, mode: "attack", target: 11, range: 6 };
const target = { x: 5, y: 0, radius: 0.5, height: 0.6 };
const self = { id: 7, attackCooldown: 30, attackReadyIn: 22, alive: true };
const projectile = { kind: "projectile", subtype: "basic", id: 21, sourceId: 7, targetId: 11 } as const;

test("one forward flight survives launch reconciliation and ends on the rendered damage tick", () => {
  const shots = new AttackFlights(25, 3, 30);
  let lastX = 0;
  for (let frame = 0; frame < 41; frame++) {
    const est = 100 + frame / 2;
    const render = est - 4.5;
    if (est === 109) {
      assert.ok(shots.confirm(11, 107));
      shots.onView({ tick: 109, self, entities: [projectile] });
    }
    if (est === 113) {
      shots.scheduleHit(11, 112);
      shots.onView({ tick: 114, self, entities: [] });
    }
    shots.update(frame * 1000 / 60, est, attacker, () => target, true, render);
    assert.equal(shots.shots.length, Number(render < 112));
    const head = shots.shots[0];
    if (head) {
      assert.ok(head.x >= lastX && head.x <= target.x - 0.78 * target.radius);
      lastX = head.x;
    }
    // An old interpolated snapshot still contains this ID for two ticks after impact.
    assert.equal(shots.covers(11, 21), est >= 109 && render < 114);
    assert.equal(shots.covers(11, 22), false);
  }
});

test("a refused order fades in place and cannot claim a later launch against the same target", () => {
  const shots = new AttackFlights(25, 8, 30);
  shots.setOrder(2);
  shots.update(0, 0, attacker, () => target, true);
  shots.renumber(2, 8);
  shots.refused(8, 50);
  const x = shots.shots[0].x;
  shots.update(80, 2.4, attacker, () => target, true);
  assert.equal(shots.shots[0].x, x);
  assert.ok(shots.shots[0].opacity < 1);
  assert.equal(shots.confirm(11, 2), false);
  shots.onView({ tick: 2, self, entities: [projectile] });
  assert.equal(shots.covers(11, 21), false);
  shots.update(180, 5.4, attacker, () => target, true);
  assert.equal(shots.shots.length, 0);
});

test("a confirmed projectile keeps flying after its shooter dies, and fades when the target leaves vision", () => {
  const shots = new AttackFlights(25, 3, 30);
  shots.update(0, 0, attacker, () => target, true);
  shots.confirm(11, 2);
  shots.onView({ tick: 3, self: { ...self, alive: false }, entities: [projectile] });
  shots.update(100, 3, attacker, () => target, false);
  assert.ok(shots.shots[0].travel > 0);
  shots.update(130, 4, attacker, () => null, false);
  shots.update(270, 8, attacker, () => null, false);
  assert.equal(shots.shots.length, 0);
  assert.equal(shots.covers(11, 21), true);
});

test("in a crossfire each disappearing projectile finishes on its own confirmed damage tick", () => {
  const body = { ...target, id: 11, kind: "drone", subtype: "melee", sourceId: null, targetId: null } as const;
  const first = { ...projectile, x: 3, y: 0, radius: 0.15 };
  const other = { ...first, id: 23, sourceId: 9, x: 5, y: 2 };
  const following = { ...first, id: 24, x: 1 };
  const before = { tick: 8, entities: [body, following, other, first], structures: [], events: [] };
  const hit = { type: "damage", attacker: 7, target: 11, tick: 9, sourceKind: "drone", damageType: "kinetic", amount: 20 } as const;
  const after = { ...before, tick: 12, entities: [body, following], events: [hit, { ...hit, attacker: 9, tick: 11 }] };
  const paths = finalApproaches(before, after);
  assert.equal(paths.get(21)?.end, 9);
  assert.equal(paths.get(23)?.end, 11);
  assert.equal(paths.size, 2);
  // The snapshot at tick 8 precedes resolution of tick 8. The following packet carries its hit.
  const boundary = finalApproaches(before, { ...after, events: [{ ...hit, tick: before.tick }] });
  assert.equal(boundary.get(first.id)?.end, before.tick);
  assert.equal(boundary.has(following.id), false);
});

test("a hidden melee flight still confirms and covers the server basic projectile", () => {
  const shots = new AttackFlights(25, 3, 30);
  assert.equal(shots.update(0, 100, attacker, () => target, true, 95.5), true);
  shots.shots[0].hideBolt = true;
  assert.equal(shots.confirm(11, 102), true);
  shots.onView({ tick: 103, self, entities: [projectile] });
  assert.equal(shots.covers(11, 21), true);
  shots.scheduleHit(11, 106);
  shots.onView({ tick: 107, self, entities: [] });
  shots.update(300, 112, attacker, () => target, true, 107.5);
  assert.equal(shots.shots.length, 0);
  assert.equal(shots.covers(11, 21), false);
});

test("a started attack is shown when ready although the target has left range; one not started is not", () => {
  // Ready at tick 122: the attack starts ATTACK_WINDUP_TICKS (7) before, if the target is in range then.
  const started = new AttackFlights(25, 3, 30);
  started.onView({ tick: 100, self, entities: [] });
  let at = { ...target };
  assert.equal(started.update(0, 114, attacker, () => at, true), false);
  assert.equal(started.swing, null, "not yet");
  started.update(0, 116, attacker, () => at, true);
  assert.equal(started.swing, 11, "started with the target in range");
  at = { ...target, x: 9 };
  assert.equal(started.update(0, 120, attacker, () => at, true), false);
  assert.equal(started.update(0, 122, attacker, () => at, true), true, "released at ready, out of range");
  assert.equal(started.swing, null);

  const missed = new AttackFlights(25, 3, 30);
  missed.onView({ tick: 100, self, entities: [] });
  assert.equal(missed.update(0, 114, attacker, () => at, true), false);
  assert.equal(missed.update(0, 122, attacker, () => at, true), false, "the target left range before the start");
  assert.equal(missed.nextReadySeconds(122, attacker, () => at, true), null);
});

test("a shot whose target runs lasts as long as the core's shot is in flight", () => {
  const shots = new AttackFlights(25, 3, 30);
  shots.update(0, 0, attacker, () => target, true);
  shots.confirm(11, 2);
  shots.onView({ tick: 3, self, entities: [projectile] });
  // The target ran far: three seconds after the foreseen hit the core's shot is still in the views.
  const far = { ...target, x: 60 };
  shots.update(3300, 99, attacker, () => far, true);
  shots.onView({ tick: 99, self, entities: [projectile] });
  shots.update(3400, 102, attacker, () => far, true);
  assert.equal(shots.shots.length, 1);
  assert.equal(shots.shots[0].withdrawn, null, "the shown shot is not taken back while the core's flies");
  assert.ok(shots.shots[0].x > 5, "and has followed its target");
  // The core's shot hits: the shown one ends on the rendered tick of the damage.
  shots.scheduleHit(11, 104);
  shots.onView({ tick: 105, self, entities: [] });
  shots.update(3600, 110, attacker, () => far, true);
  assert.equal(shots.shots.length, 0);
  assert.equal(shots.stats.takenBack, 0);
});

test("a foreseen attack starts only when the core is sure to start it: the target's place in the newest view and its drift decide", () => {
  const shots = new AttackFlights(25, 3, 30);
  // Drawn 5 m away, but the newest view has the target at 6.3 m and it can have walked 0.4 m since: out of the 6.5 m reach.
  const fleeing = { ...target, serverX: 6.3, serverY: 0, drift: 0.4 };
  assert.equal(shots.update(0, 0, attacker, () => fleeing, true), false);
  assert.equal(shots.shots.length, 0);
  // At 5.9 m with the same drift it is surely in range.
  assert.equal(shots.update(16, 0.5, attacker, () => ({ ...fleeing, serverX: 5.9 }), true), true);
  assert.equal(shots.shots.length, 1);
  // The own Operative counts where the prediction has it, not where it is drawn.
  const behind = new AttackFlights(25, 3, 30);
  assert.equal(behind.update(0, 0, { ...attacker, coreX: -2, coreY: 0 }, () => target, true), false);
  assert.equal(behind.update(16, 0.5, { ...attacker, coreX: -1, coreY: 0 }, () => target, true), true);
});
