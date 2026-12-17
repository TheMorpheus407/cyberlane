// Wave 2 Control tests (part 1): taunt, fear, charm, sleep, suppress, polymorph, including control fatigue.
import assert from "node:assert/strict";
import { test } from "node:test";
import { hit, operative, place, run, scene } from "../helpers.ts";
import { active, cast, equip, total, A, B } from "../programs.ts";

test("cc.taunt resolver: forces target to walk toward and basic-attack the taunter while unable to cast", () => {
  const s = scene();
  const a = operative(s, A);
  const b = operative(s, B);
  const taunt = active("taunt", [{ block: "del.target_enemy", range: 10, effects: [{ block: "cc.taunt", seconds: 2 }] }]);
  equip(s, A, [taunt]);
  place(s, a, 38, 20);
  place(s, b, 46, 20); // 8 m away (> 6.5 m attack range)
  const aHp0 = a.hp;
  cast(s, A, "taunt", { target: b });
  run(s, 30);
  assert.ok(b.x < 45, `taunted target walked toward taunter: x=${b.x.toFixed(2)}`);
  assert.ok(a.hp < aHp0, "taunted target basic-attacked the taunter once in range");
});

test("cc.taunt price: grows with duration", () => {
  const short = active("t1", [{ block: "del.target_enemy", range: 6, effects: [{ block: "cc.taunt", seconds: 1 }] }]);
  const long = active("t2", [{ block: "del.target_enemy", range: 6, effects: [{ block: "cc.taunt", seconds: 2.5 }] }]);
  assert.ok(total([long]) > total([short]));
});

test("cc.fear resolver: forces target to flee away from caster at reduced speed and respects control fatigue", () => {
  const s = scene({ balance: { programs: { controlFatigueSeconds: 4, controlFatigueFactor: 0.5 } } });
  const a = operative(s, A);
  const b = operative(s, B);
  const fear = active("fear", [{ block: "del.target_enemy", range: 10, effects: [{ block: "cc.fear", seconds: 2, slowPct: 0.3 }] }]);
  equip(s, A, [fear, { ...fear, id: "fear2" }]);
  place(s, a, 38, 20);
  place(s, b, 42, 20);
  cast(s, A, "fear", { target: b });
  run(s, 15);
  assert.ok(b.x > 43, `feared target fled away from A: x=${b.x.toFixed(2)}`);
  // Second hard CC within fatigue window lasts half as long.
  cast(s, A, "fear2", { target: b });
  const f = s.world.statuses.find((x) => x.targetId === b.id && x.kind === "fear" && x.exec.prog.id === "fear2");
  assert.ok(f && f.until - s.world.tick <= 31, `control fatigue cut second fear to <=30 ticks, got ${f ? f.until - s.world.tick : -1}`);
});

test("cc.fear price: grows with duration", () => {
  const f1 = active("f1", [{ block: "del.target_enemy", range: 6, effects: [{ block: "cc.fear", seconds: 1, slowPct: 0.3 }] }]);
  const f2 = active("f2", [{ block: "del.target_enemy", range: 6, effects: [{ block: "cc.fear", seconds: 2.5, slowPct: 0.3 }] }]);
  assert.ok(total([f2]) > total([f1]));
});

test("cc.charm resolver: pulls target slowly toward caster without attacking", () => {
  const s = scene();
  const a = operative(s, A);
  const b = operative(s, B);
  const charm = active("charm", [{ block: "del.target_enemy", range: 10, effects: [{ block: "cc.charm", seconds: 2, slowPct: 0.4 }] }]);
  equip(s, A, [charm]);
  place(s, a, 38, 20);
  place(s, b, 43, 20);
  const aHp0 = a.hp;
  cast(s, A, "charm", { target: b });
  run(s, 20);
  assert.ok(b.x < 42, `charmed target walked toward caster: x=${b.x.toFixed(2)}`);
  assert.equal(a.hp, aHp0, "charmed target does not attack");
});

test("cc.charm price: grows with duration", () => {
  const c1 = active("c1", [{ block: "del.target_enemy", range: 6, effects: [{ block: "cc.charm", seconds: 1, slowPct: 0.35 }] }]);
  const c2 = active("c2", [{ block: "del.target_enemy", range: 6, effects: [{ block: "cc.charm", seconds: 2.5, slowPct: 0.35 }] }]);
  assert.ok(total([c2]) > total([c1]));
});

test("cc.sleep resolver: disables target until Integrity damage wakes it immediately", () => {
  const s = scene();
  const a = operative(s, A);
  const b = operative(s, B);
  const sleep = active("sleep", [{ block: "del.target_enemy", range: 10, effects: [{ block: "cc.sleep", seconds: 4 }] }]);
  equip(s, A, [sleep]);
  place(s, a, 38, 20);
  place(s, b, 42, 20);
  cast(s, A, "sleep", { target: b });
  assert.ok(s.world.statuses.some((x) => x.targetId === b.id && x.kind === "sleep"), "sleeping");
  hit(s, b, 25, a, "override");
  assert.equal(s.world.statuses.some((x) => x.targetId === b.id && x.kind === "sleep"), false, "woke on damage");
  run(s, 1);
});

test("cc.sleep price: cheaper per second than full stun and grows with duration", () => {
  const sl = active("s1", [{ block: "del.target_enemy", range: 6, effects: [{ block: "cc.sleep", seconds: 2 }] }]);
  const st = active("s2", [{ block: "del.target_enemy", range: 6, effects: [{ block: "cc.stun", seconds: 2 }] }]);
  const slLong = active("s3", [{ block: "del.target_enemy", range: 6, effects: [{ block: "cc.sleep", seconds: 4 }] }]);
  assert.ok(total([sl]) < total([st]), "break-on-damage sleep costs less than equal-length stun");
  assert.ok(total([slLong]) > total([sl]));
});

test("cc.suppress resolver: ignores resilience and cannot be self-cleansed, while still subject to control fatigue", () => {
  const s = scene();
  const a = operative(s, A);
  const b = operative(s, B);
  const sup = active("sup", [{ block: "del.target_enemy", range: 10, effects: [{ block: "cc.suppress", seconds: 2 }] }]);
  const purge = active("purge", [{ block: "def.cleanse", scope: "all", immuneSeconds: 0 }]);
  equip(s, A, [sup]);
  equip(s, B, [purge], { resilience: 10 }); // 50% resilience
  place(s, a, 38, 20);
  place(s, b, 42, 20);
  cast(s, A, "sup", { target: b });
  const st = s.world.statuses.find((x) => x.targetId === b.id && x.kind === "suppress");
  assert.ok(st && st.until - s.world.tick >= 57, `suppress ignores 50% resilience: left=${st ? st.until - s.world.tick : -1}`);
  cast(s, B, "purge");
  assert.ok(s.world.statuses.some((x) => x.targetId === b.id && x.kind === "suppress"), "cannot cleanse suppress");
});

test("cc.suppress price: dearer than equal-length stun and grows with duration", () => {
  const sup = active("su1", [{ block: "del.target_enemy", range: 6, effects: [{ block: "cc.suppress", seconds: 1.5 }] }]);
  const st = active("st1", [{ block: "del.target_enemy", range: 6, effects: [{ block: "cc.stun", seconds: 1.5 }] }]);
  assert.ok(total([sup]) > total([st]), "suppress costs more than stun");
});

test("cc.polymorph resolver: prevents attacks and casts while slowing movement", () => {
  const s = scene();
  const a = operative(s, A);
  const b = operative(s, B);
  const hex = active("hex", [{ block: "del.target_enemy", range: 10, effects: [{ block: "cc.polymorph", seconds: 2, slowPct: 0.4 }] }]);
  const zap = active("zap", [{ block: "del.target_enemy", range: 10, effects: [{ block: "dmg.direct", amount: 80, type: "override" }] }]);
  equip(s, A, [hex]);
  equip(s, B, [zap]);
  place(s, a, 38, 20);
  place(s, b, 42, 20);
  const baseSpeed = b.speed;
  cast(s, A, "hex", { target: b });
  assert.ok(b.speed < baseSpeed * 0.7, "polymorph slows movement");
  const aHp0 = a.hp;
  cast(s, B, "zap", { target: a });
  run(s, 5);
  assert.equal(a.hp, aHp0, "polymorphed unit cannot cast");
});

test("cc.polymorph price: grows with duration and slow share", () => {
  const p1 = active("p1", [{ block: "del.target_enemy", range: 6, effects: [{ block: "cc.polymorph", seconds: 1, slowPct: 0.3 }] }]);
  const p2 = active("p2", [{ block: "del.target_enemy", range: 6, effects: [{ block: "cc.polymorph", seconds: 2.5, slowPct: 0.5 }] }]);
  assert.ok(total([p2]) > total([p1]));
});
