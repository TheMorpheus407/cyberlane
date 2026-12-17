// Wave 2 Control tests (part 2): blind, disarm, ground, tether, break.
import assert from "node:assert/strict";
import { test } from "node:test";
import { hit, operative, orderAttack, place, run, scene } from "../helpers.ts";
import { active, cast, equip, total, A, B } from "../programs.ts";

test("cc.blind resolver: causes target's basic attacks to miss while its Programs still land", () => {
  const s = scene();
  const a = operative(s, A);
  const b = operative(s, B);
  const blind = active("blind", [{ block: "del.target_enemy", range: 10, effects: [{ block: "cc.blind", seconds: 3 }] }]);
  equip(s, A, [blind]);
  place(s, a, 38, 20);
  place(s, b, 42, 20);
  cast(s, A, "blind", { target: b });
  const aHp0 = a.hp;
  hit(s, a, 90, b, "override", "basicAttack");
  assert.equal(a.hp, aHp0, "blinded basic attack missed");
  hit(s, a, 50, b, "override", "program");
  assert.equal(a.hp, aHp0 - 50, "Program still hits while blinded");
  run(s, 1);
});

test("cc.blind price: grows with duration", () => {
  const b1 = active("b1", [{ block: "del.target_enemy", range: 6, effects: [{ block: "cc.blind", seconds: 1 }] }]);
  const b2 = active("b2", [{ block: "del.target_enemy", range: 6, effects: [{ block: "cc.blind", seconds: 3 }] }]);
  assert.ok(total([b2]) > total([b1]));
});

test("cc.disarm resolver: stops target from firing basic attacks while allowing Programs", () => {
  const s = scene();
  const a = operative(s, A);
  const b = operative(s, B);
  const disarm = active("disarm", [{ block: "del.target_enemy", range: 10, effects: [{ block: "cc.disarm", seconds: 2 }] }]);
  const bolt = active("bolt", [{ block: "del.target_enemy", range: 10, effects: [{ block: "dmg.direct", amount: 75, type: "override" }] }]);
  equip(s, A, [disarm]);
  equip(s, B, [bolt]);
  place(s, a, 38, 20);
  place(s, b, 42, 20);
  cast(s, A, "disarm", { target: b });
  const aHp0 = a.hp;
  orderAttack(s, B, a);
  run(s, 20);
  assert.equal(a.hp, aHp0, "disarmed unit cannot fire basic attacks");
  cast(s, B, "bolt", { target: a });
  run(s, 3);
  assert.ok(aHp0 - a.hp >= 70, "disarmed unit can still cast Programs");
});

test("cc.disarm price: grows with duration", () => {
  const d1 = active("d1", [{ block: "del.target_enemy", range: 6, effects: [{ block: "cc.disarm", seconds: 1 }] }]);
  const d2 = active("d2", [{ block: "del.target_enemy", range: 6, effects: [{ block: "cc.disarm", seconds: 3 }] }]);
  assert.ok(total([d2]) > total([d1]));
});

test("cc.ground resolver: blocks blinks and dashes while permitting non-mobility casts", () => {
  const s = scene();
  const a = operative(s, A);
  const b = operative(s, B);
  const ground = active("ground", [{ block: "del.target_enemy", range: 10, effects: [{ block: "cc.ground", seconds: 3 }] }]);
  const blink = active("blink", [{ block: "mob.blink", distance: 5 }]);
  const shield = active("shield", [{ block: "def.shield", amount: 80, seconds: 2 }]);
  equip(s, A, [ground]);
  equip(s, B, [blink, shield]);
  place(s, a, 38, 20);
  place(s, b, 42, 20);
  cast(s, A, "ground", { target: b });
  const bx0 = b.x;
  cast(s, B, "blink", { x: 47, y: 20 });
  assert.equal(b.x, bx0, "grounded unit cannot blink");
  cast(s, B, "shield");
  assert.ok(b.shield >= 80, "non-mobility Program still works while grounded");
});

test("cc.ground price: grows with duration", () => {
  const g1 = active("g1", [{ block: "del.target_enemy", range: 6, effects: [{ block: "cc.ground", seconds: 1 }] }]);
  const g2 = active("g2", [{ block: "del.target_enemy", range: 6, effects: [{ block: "cc.ground", seconds: 4 }] }]);
  assert.ok(total([g2]) > total([g1]));
});

test("cc.tether resolver: triggers onHold if target stays in range, snaps harmlessly if target escapes", () => {
  const tether = active("chain", [
    { block: "del.target_enemy", range: 8, effects: [{ block: "cc.tether", to: "caster", seconds: 1, breakRange: 5, onHold: [{ block: "dmg.direct", amount: 100, type: "override" }] }] },
  ]);

  // Case 1: stays within 5 m -> takes 100 damage after 1 s.
  const s1 = scene();
  equip(s1, A, [tether]);
  place(s1, operative(s1, A), 40, 20);
  place(s1, operative(s1, B), 43, 20);
  const hp1 = operative(s1, B).hp;
  cast(s1, A, "chain", { target: operative(s1, B) });
  run(s1, 35);
  assert.ok(hp1 - operative(s1, B).hp > 90, "tether held and fired onHold");

  // Case 2: moves past 5 m before 1 s -> snaps without firing onHold.
  const s2 = scene();
  equip(s2, A, [tether]);
  place(s2, operative(s2, A), 40, 20);
  place(s2, operative(s2, B), 43, 20);
  const hp2 = operative(s2, B).hp;
  cast(s2, A, "chain", { target: operative(s2, B) });
  place(s2, operative(s2, B), 50, 20);
  run(s2, 35);
  assert.equal(hp2 - operative(s2, B).hp, 0, "tether snapped when target left breakRange");
});

test("cc.tether price: wider breakRange and shorter fuse cost more", () => {
  const make = (seconds: number, breakRange: number) =>
    active("t", [{ block: "del.target_enemy", range: 8, effects: [{ block: "cc.tether", to: "caster", seconds, breakRange, onHold: [{ block: "cc.stun", seconds: 1.5 }] }] }]);
  assert.ok(total([make(1.5, 9)]) > total([make(1.5, 4)]), "wider breakRange harder to escape -> higher price");
  assert.ok(total([make(0.75, 6)]) > total([make(3, 6)]), "shorter fuse harder to escape -> higher price");
});

test("cc.break resolver: suspends target's passive standing bonuses and on-hit Daemons for duration", () => {
  const s = scene();
  const a = operative(s, A);
  const b = operative(s, B);
  const brk = active("brk", [{ block: "del.target_enemy", range: 10, effects: [{ block: "cc.break", seconds: 2 }] }]);
  const passivePower = { id: "pow", root: { block: "act.passive", standing: [{ block: "st.buff", stat: "weaponPower", amount: 50 }] } };
  const onHit = {
    id: "spark",
    root: {
      block: "act.passive",
      trigger: { block: "trg.on_attack_hit", affects: ["operative"], effects: [{ block: "dmg.direct", amount: 100, type: "override" }] },
    },
  };
  equip(s, A, [brk]);
  equip(s, B, [passivePower, onHit]);
  place(s, a, 38, 20);
  place(s, b, 42, 20);
  run(s, 2);
  assert.equal(b.atkDamage, 100, "standing Daemon active before Break");

  cast(s, A, "brk", { target: b });
  assert.equal(b.atkDamage, 50, "standing Daemon weaponPower suspended during Break");
  const aHp0 = a.hp;
  hit(s, a, 10, b, "override", "basicAttack");
  run(s, 3);
  assert.ok(aHp0 - a.hp < 20, `on-hit Daemon suppressed during Break: dmg=${(aHp0 - a.hp).toFixed(1)}`);

  // Once Break expires, standing Daemon returns automatically.
  run(s, 70);
  assert.equal(b.atkDamage, 100, "standing Daemon restored after Break expires");
});

test("cc.break price: grows with duration", () => {
  const k1 = active("k1", [{ block: "del.target_enemy", range: 6, effects: [{ block: "cc.break", seconds: 1 }] }]);
  const k2 = active("k2", [{ block: "del.target_enemy", range: 6, effects: [{ block: "cc.break", seconds: 4 }] }]);
  assert.ok(total([k2]) > total([k1]));
});
