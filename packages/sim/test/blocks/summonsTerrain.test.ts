// Wave 7 Summons & Terrain tests: wld.turret, wld.pet, wld.clone, wld.wall, wld.enclosure, wld.pickup,
// wld.smoke, ter.brush, destructible traps/walls, plus strict fog checks for smoke and brush.
import assert from "node:assert/strict";
import { test } from "node:test";
import { hit, operative, place, run, scene, send, view } from "../helpers.ts";
import { active, cast, equip, total, A, B } from "../programs.ts";

test("wld.turret resolver: deploys stationary turret that attacks visible enemies and respects maxActive", () => {
  const s = scene();
  const a = operative(s, A);
  const b = operative(s, B);
  equip(s, A, [
    active("tur", [{ block: "wld.turret", range: 6, attackRange: 8, integrity: 250, amount: 40, aps: 1.5, seconds: 15, maxActive: 1 }], {
      charges: { block: "act.charges", max: 2, sources: [{ block: "rch.time", seconds: 10 }] },
    }),
  ]);
  place(s, a, 38, 20);
  place(s, b, 45, 20);
  const b0 = b.hp;
  cast(s, A, "tur", { x: 40, y: 20 });
  run(s, 45);
  assert.ok(b0 - b.hp > 40, `turret shot enemy Operative: lost ${(b0 - b.hp).toFixed(1)}`);
  cast(s, A, "tur", { x: 36, y: 20 });
  run(s, 3);
  assert.equal(s.world.entities.filter((e) => e.subtype === "turret" && e.alive).length, 1, "maxActive cap enforced");
});

test("wld.turret price: grows with damage, fire rate, integrity, attackRange and maxActive", () => {
  const base = active("t0", [{ block: "wld.turret", range: 5, attackRange: 5, integrity: 150, amount: 15, aps: 0.8, seconds: 10, maxActive: 1 }]);
  const moreDmg = active("t1", [{ block: "wld.turret", range: 5, attackRange: 5, integrity: 150, amount: 50, aps: 0.8, seconds: 10, maxActive: 1 }]);
  const moreAps = active("t2", [{ block: "wld.turret", range: 5, attackRange: 5, integrity: 150, amount: 15, aps: 1.8, seconds: 10, maxActive: 1 }]);
  const moreHp = active("t3", [{ block: "wld.turret", range: 5, attackRange: 5, integrity: 600, amount: 15, aps: 0.8, seconds: 10, maxActive: 1 }]);
  const moreRange = active("t4", [{ block: "wld.turret", range: 5, attackRange: 9, integrity: 150, amount: 15, aps: 0.8, seconds: 10, maxActive: 1 }]);
  const moreActive = active("t5", [{ block: "wld.turret", range: 5, attackRange: 5, integrity: 150, amount: 15, aps: 0.8, seconds: 10, maxActive: 3 }]);
  assert.ok(total([moreDmg]) > total([base]), "higher damage costs more");
  assert.ok(total([moreAps]) > total([base]), "higher fire rate costs more");
  assert.ok(total([moreHp]) > total([base]), "higher integrity costs more");
  assert.ok(total([moreRange]) > total([base]), "wider attackRange costs more");
  assert.ok(total([moreActive]) > total([base]), "higher maxActive costs more");
});

test("wld.pet resolver: summons mobile combat pet that chases and attacks enemy", () => {
  const s = scene();
  const a = operative(s, A);
  const b = operative(s, B);
  equip(s, A, [active("pet", [{ block: "wld.pet", integrity: 350, moveSpeed: 6, attackRange: 2, amount: 45, aps: 1.5, seconds: 15, maxActive: 1 }])]);
  place(s, a, 38, 20);
  place(s, b, 43, 20);
  const b0 = b.hp;
  cast(s, A, "pet");
  run(s, 60);
  assert.ok(b0 - b.hp > 40, `pet chased and struck enemy: lost ${(b0 - b.hp).toFixed(1)}`);
});

test("wld.pet price: grows with damage, integrity, speed and maxActive", () => {
  const base = active("p0", [{ block: "wld.pet", integrity: 200, moveSpeed: 4, attackRange: 1.5, amount: 20, aps: 0.8, seconds: 10, maxActive: 1 }]);
  const moreDmg = active("p1", [{ block: "wld.pet", integrity: 200, moveSpeed: 4, attackRange: 1.5, amount: 60, aps: 0.8, seconds: 10, maxActive: 1 }]);
  const moreHp = active("p2", [{ block: "wld.pet", integrity: 700, moveSpeed: 4, attackRange: 1.5, amount: 20, aps: 0.8, seconds: 10, maxActive: 1 }]);
  const faster = active("p3", [{ block: "wld.pet", integrity: 200, moveSpeed: 7, attackRange: 1.5, amount: 20, aps: 0.8, seconds: 10, maxActive: 1 }]);
  const moreActive = active("p4", [{ block: "wld.pet", integrity: 200, moveSpeed: 4, attackRange: 1.5, amount: 20, aps: 0.8, seconds: 10, maxActive: 2 }]);
  assert.ok(total([moreDmg]) > total([base]), "higher damage costs more");
  assert.ok(total([moreHp]) > total([base]), "higher integrity costs more");
  assert.ok(total([faster]) > total([base]), "higher moveSpeed costs more");
  assert.ok(total([moreActive]) > total([base]), "higher maxActive costs more");
});

test("wld.clone resolver: attacks at damageShare and takes amplified damageTakenMul", () => {
  const s = scene();
  const a = operative(s, A);
  const b = operative(s, B);
  equip(s, A, [active("cln", [{ block: "wld.clone", damageShare: 0.5, damageTakenMul: 2, integrity: 400, seconds: 10 }])]);
  place(s, a, 38, 20);
  place(s, b, 43, 20);
  const b0 = b.hp;
  cast(s, A, "cln");
  run(s, 40);
  const cl = s.world.entities.find((e) => e.subtype === "clone" && e.alive);
  assert.ok(cl, "clone spawned");
  assert.ok(b0 - b.hp > 15, `clone attacked enemy: lost ${(b0 - b.hp).toFixed(1)}`);
  const clHp0 = cl.hp;
  hit(s, cl, 50, b, "override");
  assert.ok(clHp0 - cl.hp > 95, `clone took 2x amplified damage: lost ${(clHp0 - cl.hp).toFixed(1)}`);
});

test("wld.clone price: grows with damageShare and lowers when damageTakenMul is higher", () => {
  const base = active("c0", [{ block: "wld.clone", damageShare: 0.2, damageTakenMul: 2, integrity: 400, seconds: 10 }]);
  const moreShare = active("c1", [{ block: "wld.clone", damageShare: 0.6, damageTakenMul: 2, integrity: 400, seconds: 10 }]);
  const fragile = active("c2", [{ block: "wld.clone", damageShare: 0.2, damageTakenMul: 3, integrity: 400, seconds: 10 }]);
  assert.ok(total([moreShare]) > total([base]), "higher damageShare costs more");
  assert.ok(total([fragile]) < total([base]), "higher damageTakenMul lowers price");
});

test("wld.wall resolver: blocks walking units and breaks when destructible integrity reaches 0", () => {
  const s = scene();
  const a = operative(s, A);
  const b = operative(s, B);
  equip(s, A, [active("wall", [{ block: "wld.wall", range: 10, width: 6, seconds: 4, integrity: 100 }])]);
  place(s, a, 35, 20);
  place(s, b, 44, 20);
  cast(s, A, "wall", { x: 41, y: 20 });
  run(s, 3);
  const pillars = s.world.entities.filter((e) => e.kind === "zone" && e.subtype === "wall" && e.alive);
  assert.ok(pillars.length >= 3, "wall pillars spawned");
  // Enemy trying to walk straight through the wall at x=41 is blocked.
  send(s, B, { type: "move", x: 36, y: 20 });
  run(s, 20);
  assert.ok(b.x > 41.2, `wall blocked walking Operative: b.x=${b.x.toFixed(2)}`);
  // Destructible wall segment breaks when damaged to 0.
  hit(s, pillars[0], 150, b, "override");
  run(s, 2);
  assert.equal(pillars[0].alive, false, "destructible wall pillar destroyed");
});

test("wld.wall price: grows with width and duration, discounts when destructible", () => {
  const base = active("w0", [{ block: "wld.wall", range: 8, width: 3, seconds: 2, integrity: 0 }]);
  const wider = active("w1", [{ block: "wld.wall", range: 8, width: 6, seconds: 2, integrity: 0 }]);
  const longer = active("w2", [{ block: "wld.wall", range: 8, width: 3, seconds: 6, integrity: 0 }]);
  const destructible = active("w3", [{ block: "wld.wall", range: 8, width: 3, seconds: 2, integrity: 150 }]);
  assert.ok(total([wider]) > total([base]), "wider wall costs more");
  assert.ok(total([longer]) > total([base]), "longer wall costs more");
  assert.ok(total([destructible]) < total([base]), "destructible wall costs less than indestructible");
});

test("wld.enclosure resolver: rings target point with blocking wall pillars", () => {
  const s = scene();
  const a = operative(s, A);
  const b = operative(s, B);
  equip(s, A, [active("cage", [{ block: "wld.enclosure", range: 10, radius: 3, seconds: 4, integrity: 0 }])]);
  place(s, a, 36, 20);
  place(s, b, 42, 20);
  cast(s, A, "cage", { x: 42, y: 20 });
  run(s, 3);
  send(s, B, { type: "move", x: 52, y: 20 });
  run(s, 30);
  assert.ok(b.x < 45, `enclosure trapped walking enemy inside ring: b.x=${b.x.toFixed(2)}`);
});

test("wld.enclosure price: grows with duration and radius", () => {
  const base = active("e0", [{ block: "wld.enclosure", range: 8, radius: 2.5, seconds: 1.5, integrity: 0 }]);
  const wider = active("e1", [{ block: "wld.enclosure", range: 8, radius: 5, seconds: 1.5, integrity: 0 }]);
  const longer = active("e2", [{ block: "wld.enclosure", range: 8, radius: 2.5, seconds: 5, integrity: 0 }]);
  assert.ok(total([wider]) > total([base]), "wider enclosure costs more");
  assert.ok(total([longer]) > total([base]), "longer enclosure costs more");
});

test("wld.pickup resolver: orb collected on touch heals Operative and vanishes", () => {
  const s = scene();
  const a = operative(s, A);
  equip(s, A, [active("orb", [{ block: "wld.pickup", range: 8, radius: 1.5, seconds: 10, who: "ally", onPickup: [{ block: "def.heal", amount: 120 }] }])]);
  place(s, a, 38, 20);
  a.hp = 300;
  cast(s, A, "orb", { x: 40, y: 20 });
  run(s, 5);
  place(s, a, 40, 20);
  run(s, 3);
  assert.ok(a.hp >= 415, `stepping onto pickup healed Operative: hp=${a.hp.toFixed(1)}`);
  assert.equal(s.world.entities.filter((e) => e.kind === "zone" && e.subtype === "pickup" && !e.removed).length, 0, "pickup consumed");
});

test("wld.pickup price: self/ally pickup costs more than open-to-any pickup", () => {
  const ally = active("p1", [{ block: "wld.pickup", range: 6, radius: 1.2, seconds: 10, who: "ally", onPickup: [{ block: "def.heal", amount: 100 }] }]);
  const any = active("p2", [{ block: "wld.pickup", range: 6, radius: 1.2, seconds: 10, who: "any", onPickup: [{ block: "def.heal", amount: 100 }] }]);
  assert.ok(total([ally]) > total([any]));
});

test("wld.smoke resolver: blocks enemy line of sight across cloud with byte-identical fog view", () => {
  const mk = (bx: number) => {
    const s = scene();
    const a = operative(s, A);
    const b = operative(s, B);
    equip(s, B, [active("smk", [{ block: "wld.smoke", range: 10, radius: 3, seconds: 5 }])]);
    place(s, a, 33, 20);
    place(s, b, 50, 20); // 17 m apart -> in fog; smoke range 10 reaches x=43 cleanly!
    cast(s, B, "smk", { x: 43, y: 20 });
    // The cast shows the caster for the reveal time (spec v3 section 7, concealment); the hiding begins after it.
    run(s, 3 + s.ctx.rules.revealAfterActTicks);
    // Move A to 38 and B behind the smoke at x=43 (within A's 14 m vision, blocked by smoke).
    place(s, a, 38, 20);
    place(s, b, bx, 20);
    run(s, 2);
    return s;
  };
  const x = mk(47);
  const y = mk(49);
  assert.equal(view(x, A).entities.filter((e) => e.kind === "operative" && e.team === "B").length, 0, "smoke blocks sight line");
  assert.equal(JSON.stringify(view(x, A)), JSON.stringify(view(y, A)), "smoked enemy leaves byte-identical view");
});

test("wld.smoke price: grows with radius and duration", () => {
  const base = active("s0", [{ block: "wld.smoke", range: 8, radius: 2, seconds: 2 }]);
  const wider = active("s1", [{ block: "wld.smoke", range: 8, radius: 5, seconds: 2 }]);
  const longer = active("s2", [{ block: "wld.smoke", range: 8, radius: 2, seconds: 8 }]);
  assert.ok(total([wider]) > total([base]), "wider smoke costs more");
  assert.ok(total([longer]) > total([base]), "longer smoke costs more");
});

test("ter.brush resolver: hides unit standing inside temporary cover patch from outside enemies", () => {
  const s = scene();
  const a = operative(s, A);
  const b = operative(s, B);
  equip(s, B, [active("br", [{ block: "ter.brush", range: 10, radius: 2.5, seconds: 20, maxActive: 2 }])]);
  place(s, a, 38, 20);
  place(s, b, 45, 20);
  assert.equal(view(s, A).entities.filter((e) => e.kind === "operative" && e.team === "B").length, 1, "visible before brush");
  cast(s, B, "br", { x: 45, y: 20 });
  // The cast shows the caster for the reveal time (spec v3 section 7, concealment); the hiding begins after it.
  run(s, 3 + s.ctx.rules.revealAfterActTicks);
  assert.ok(b.coverId >= 10000, `unit inside ter.brush has temporary coverId: ${b.coverId}`);
  assert.equal(view(s, A).entities.filter((e) => e.kind === "operative" && e.team === "B").length, 0, "hidden inside temporary brush");
  // Stepping inside the same brush reveals B.
  place(s, a, 44.5, 20);
  assert.equal(view(s, A).entities.filter((e) => e.kind === "operative" && e.team === "B").length, 1, "revealed from inside same brush");
});

test("ter.brush price: grows with radius, lifetime and maxActive", () => {
  const base = active("b0", [{ block: "ter.brush", range: 8, radius: 1.5, seconds: 10, maxActive: 1 }]);
  const wider = active("b1", [{ block: "ter.brush", range: 8, radius: 3.5, seconds: 10, maxActive: 1 }]);
  const longer = active("b2", [{ block: "ter.brush", range: 8, radius: 1.5, seconds: 50, maxActive: 1 }]);
  const moreActive = active("b3", [{ block: "ter.brush", range: 8, radius: 1.5, seconds: 10, maxActive: 3 }]);
  assert.ok(total([wider]) > total([base]), "wider brush costs more");
  assert.ok(total([longer]) > total([base]), "longer brush costs more");
  assert.ok(total([moreActive]) > total([base]), "higher maxActive costs more");
});
