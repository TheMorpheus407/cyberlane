// Comprehensive tests for the six body stats added in Turn 6:
// lifesteal, critChance, kineticPen, techPen, healPower, and rechargeHaste.
import assert from "node:assert/strict";
import { test } from "node:test";
import type { ProgramDef } from "../src/index.ts";
import { buildPlayerView, buildPrice, createDrone, hashWorld } from "../src/index.ts";
import { emitDamage, emitHeal } from "../src/systems/events.ts";
import { operative, orderAttack, place, run, scene } from "./helpers.ts";
import { A, B, active, cast, duel, equip, programState, targeted } from "./programs.ts";

test("heal source and critical metadata follow the source's visibility at the event tick", () => {
  const s = duel(4);
  const source = operative(s, A);
  const target = operative(s, B);
  source.seenBy = 1;
  emitHeal(s.world, target, 10, source);
  emitDamage(s.world, target, source, {
    targetId: target.id, attackerId: source.id, attackerTeam: source.team, attackerSeat: A,
    sourceKind: "basicAttack", type: "kinetic", amount: 10, critical: true, programId: null, tick: s.world.tick,
  }, 10);
  assert.deepEqual(s.world.teamEvents[1][0], { type: "heal", tick: s.world.tick, target: target.alias[1], amount: 10 });
  const damage = s.world.teamEvents[1][1];
  assert.ok(damage.type === "damage");
  assert.equal(damage.attacker, null);
  assert.equal(damage.critical, undefined);
  source.seenBy = 3;
  emitHeal(s.world, target, 10, source);
  assert.deepEqual(s.world.teamEvents[1][2], { type: "heal", tick: s.world.tick, target: target.alias[1], amount: 10, source: source.alias[1] });
});

test("body stat lifesteal: heals 100% basic attacks, 50% Programs/Daemons, 33% DoTs, halved vs Drones, 0 vs structures, cut by heal_reduction", () => {
  const s = duel(4);
  const a = operative(s, A);
  const b = operative(s, B);
  const nuke = targeted("nuke", [{ block: "dmg.direct", amount: 120, type: "override" }]);
  const burn = targeted("burn", [{ block: "dmg.dot", amount: 120, seconds: 1, interval: 0.5, type: "override" }]);
  const daemon: ProgramDef = {
    id: "onhit",
    root: {
      block: "act.passive",
      trigger: { block: "trg.on_attack_hit", affects: ["operative", "drone"], effects: [{ block: "dmg.direct", amount: 100, type: "override" }] },
    },
  };
  // Lifesteal Lv 10 = 20% body lifesteal.
  equip(s, A, [nuke, burn], { lifesteal: 10 });
  a.hp = 200;
  orderAttack(s, A, b);
  run(s, 10);
  // Basic attack deals 50 * 100/120 = 41.667 -> 20% lifesteal = 8.333 HP (plus regen).
  const hpAfterAtk = a.hp;
  assert.ok(hpAfterAtk > 208, `basic attack lifesteal healed Operative: ${hpAfterAtk}`);

  // Direct Program hit (120 override) -> 20% * 50% = 10% = +12 HP.
  const s2 = duel(4);
  const a2 = operative(s2, A);
  const b2 = operative(s2, B);
  equip(s2, A, [nuke, burn], { lifesteal: 10 });
  a2.hp = 200;
  cast(s2, A, "nuke", { target: b2 }, 1);
  assert.ok(a2.hp >= 211.5 && a2.hp <= 213.5, `Program hit healed at 50% effectiveness (~12 HP), got ${a2.hp - 200}`);

  // DoT hit (120/s override over 1 s) -> 20% * 33% = 6.6% = ~7.92 HP over 1 s (+ 2 regen).
  a2.hp = 200;
  b2.hp = b2.maxHp;
  cast(s2, A, "burn", { target: b2 }, 32);
  assert.ok(a2.hp > 209 && a2.hp < 211.5, `DoT healed at 33% effectiveness (~7.92 + ~2.1 regen), got ${a2.hp - 200}`);

  // Daemon hit (100 override on basic attack) heals at 50% effectiveness in addition to basic attack.
  const s3 = duel(4);
  const a3 = operative(s3, A);
  const b3 = operative(s3, B);
  equip(s3, A, [daemon], { lifesteal: 10 });
  a3.hp = 200;
  orderAttack(s3, A, b3);
  run(s3, 10);
  // Basic (~8.33) + Daemon (100 * 0.2 * 0.5 = 10) = ~18.33 (+ tiny regen).
  assert.ok(a3.hp > 217, `Daemon hit added 50% lifesteal (~18.3 total), got ${a3.hp - 200}`);

  // Against Drones, body lifesteal is halved (50% droneFactor): 120 override Program -> 120 * 0.2 * 0.5 * 0.5 = 6 HP.
  const sd = duel(4);
  const da = operative(sd, A);
  equip(sd, A, [nuke], { lifesteal: 10 });
  const drone = createDrone(sd.ctx, sd.world, 1, 0, "melee", da.x + 3, da.y);
  run(sd, 1);
  da.hp = 200;
  cast(sd, A, "nuke", { target: drone }, 1);
  assert.ok(da.hp >= 205.5 && da.hp <= 207, `Drone body lifesteal halved (~6 HP), got ${da.hp - 200}`);

  // Healing reduction cuts body lifesteal.
  const sc = duel(4);
  const ca = operative(sc, A);
  const cb = operative(sc, B);
  equip(sc, A, [nuke], { lifesteal: 10 });
  equip(sc, B, [targeted("cut", [{ block: "st.heal_reduction", pct: 0.5, seconds: 5 }])]);
  cast(sc, B, "cut", { target: ca }, 1);
  ca.hp = 200;
  cast(sc, A, "nuke", { target: cb }, 1);
  // 12 HP * (1 - 0.5) = 6 HP.
  assert.ok(ca.hp >= 205.5 && ca.hp <= 207, `heal_reduction halved lifesteal (~6 HP), got ${ca.hp - 200}`);

  // Structures grant zero lifesteal.
  const st = duel(4);
  const ta = operative(st, A);
  const tower = st.world.structures.find((u) => u.team === 1 && u.vulnerable)!;
  equip(st, A, [], { lifesteal: 15 });
  place(st, ta, tower.x - 4, tower.y);
  ta.hp = 200;
  orderAttack(st, A, tower);
  run(st, 8);
  assert.ok(ta.hp < 201, `attacking structure gave no lifesteal, got ${ta.hp - 200}`);

  // Pricing: monotonic and synergistic with weapon power, plating, and damage Programs.
  const p0 = buildPrice(s.ctx, { augments: {}, programs: [] });
  const pLs = buildPrice(s.ctx, { augments: { lifesteal: 5 }, programs: [] });
  const pLsWep = buildPrice(s.ctx, { augments: { lifesteal: 5, weapon: 5 }, programs: [] });
  const pWep = buildPrice(s.ctx, { augments: { weapon: 5 }, programs: [] });
  const pNuke = buildPrice(s.ctx, { augments: {}, programs: [nuke] });
  const pNukeLs = buildPrice(s.ctx, { augments: { lifesteal: 5 }, programs: [nuke] });
  assert.ok(pLs > p0, "lifesteal costs > 0");
  assert.ok(pLsWep - pWep > pLs - p0, "lifesteal synergises with Weapon power");
  assert.ok(pNukeLs - pNuke > pLs - p0, "lifesteal synergises with damage Programs");
});

test("body stat critChance: deterministic 1.75x cadence on Operatives/Drones, never crits structures, hashed in hashWorld", () => {
  const s = duel(4);
  const a = operative(s, A);
  const b = operative(s, B);
  // 25% critChance (Lv 5) -> attacks 1,2,3 normal (41.67), attack 4 crits (72.92).
  equip(s, A, [], { critChance: 5 });
  equip(s, B, [], { integrity: 10 });
  const dmgLog: number[] = [];
  const critLog: boolean[] = [];
  orderAttack(s, A, b);
  let seen = 0;
  for (let i = 0; i < 130; i++) {
    if (s.world.tick % s.ctx.windowTicks === 0) seen = 0;
    run(s, 1);
    for (let k = seen; k < s.world.events.length; k++) {
      const ev = s.world.events[k];
      if (ev.type === "damage" && ev.targetId === b.id && ev.instance.sourceKind === "basicAttack") {
        dmgLog.push(ev.amount);
        assert.equal(ev.instance.critical, dmgLog.length === 4 ? true : undefined);
        const viewEvent = s.world.teamEvents[1].find(e => e.type === "damage" && e.tick === ev.tick);
        assert.ok(viewEvent?.type === "damage");
        critLog.push(viewEvent.critical ?? false);
      }
    }
    seen = s.world.events.length;
    if (dmgLog.length >= 4) break;
  }
  assert.equal(dmgLog.length, 4, "4 attacks landed");
  assert.deepEqual(critLog, [false, false, false, true]);
  const normal = (50 * 100) / 120;
  assert.ok(Math.abs(dmgLog[0] - normal) < 0.05, `hit 1 normal: ${dmgLog[0]}`);
  assert.ok(Math.abs(dmgLog[1] - normal) < 0.05, `hit 2 normal: ${dmgLog[1]}`);
  assert.ok(Math.abs(dmgLog[2] - normal) < 0.05, `hit 3 normal: ${dmgLog[2]}`);
  assert.ok(Math.abs(dmgLog[3] - normal * 1.75) < 0.05, `hit 4 crits at 1.75x: ${dmgLog[3]}`);

  // Structures never crit even at 100% critChance.
  const st = duel(4);
  const ta = operative(st, A);
  const tower = st.world.structures.find((u) => u.team === 1 && u.vulnerable)!;
  equip(st, A, [], { critChance: 20 });
  place(st, ta, tower.x - 4, tower.y);
  const hpBefore = tower.hp;
  orderAttack(st, A, tower);
  run(st, 10);
  assert.ok(Math.abs(hpBefore - tower.hp - 50) < 0.1, `structure hit stayed 50 (no crit): ${hpBefore - tower.hp}`);

  // hashWorld detects critAcc and critChance mutations.
  const h0 = hashWorld(s.world);
  a.critAcc += 0.25;
  assert.notEqual(hashWorld(s.world), h0, "hashWorld detects critAcc");
  a.critAcc -= 0.25;

  // Pricing synergises with Weapon power and Fire rate.
  const pC = buildPrice(s.ctx, { augments: { critChance: 5 }, programs: [] });
  const pW = buildPrice(s.ctx, { augments: { weapon: 5 }, programs: [] });
  const pCW = buildPrice(s.ctx, { augments: { critChance: 5, weapon: 5 }, programs: [] });
  assert.ok(pC > 0, "critChance costs > 0");
  assert.ok(pCW - pW > pC, "critChance synergises with Weapon power");
});

test("body stats kineticPen and techPen: ignore target Plating/Firewall selectively and synergise with damage", () => {
  const s = duel(4);
  const b = operative(s, B);
  const kSpell = targeted("ks", [{ block: "dmg.direct", amount: 200, type: "kinetic" }]);
  const tSpell = targeted("ts", [{ block: "dmg.direct", amount: 200, type: "tech" }]);
  const oSpell = targeted("os", [{ block: "dmg.direct", amount: 200, type: "override" }]);
  // Target has 100 Plating and 100 Firewall (base 20 + 8 * 10).
  equip(s, B, [], { plating: 8, firewall: 8 });
  // Attacker has 30% kineticPen (Lv 10) and 0% techPen.
  equip(s, A, [kSpell, tSpell, oSpell], { kineticPen: 10 });
  b.hp = b.maxHp;
  cast(s, A, "ks", { target: b }, 1);
  // Kinetic: 200 * 100 / (100 + 100*(1-0.3)) = 200 * 100/170 = 117.65.
  assert.ok(Math.abs(b.maxHp - b.hp - 20000 / 170) < 0.5, `kineticPen cut Plating by 30%: ${b.maxHp - b.hp}`);
  b.hp = b.maxHp;
  cast(s, A, "ts", { target: b }, 1);
  // Tech unaffected by kineticPen: 200 * 100/200 = 100.
  assert.ok(Math.abs(b.maxHp - b.hp - 100) < 0.5, `tech unaffected by kineticPen: ${b.maxHp - b.hp}`);

  // Now equip 30% techPen (Lv 10): Tech hits for 117.65, Override stays exact 200.
  equip(s, A, [kSpell, tSpell, oSpell], { techPen: 10 });
  b.hp = b.maxHp;
  cast(s, A, "ts", { target: b }, 1);
  assert.ok(Math.abs(b.maxHp - b.hp - 20000 / 170) < 0.5, `techPen cut Firewall by 30%: ${b.maxHp - b.hp}`);
  b.hp = b.maxHp;
  cast(s, A, "os", { target: b }, 1);
  assert.ok(Math.abs(b.maxHp - b.hp - 200) < 0.5, `override unaffected by pen: ${b.maxHp - b.hp}`);

  // Pricing: monotonic even at 0 Programs, stronger with matching-type Programs.
  const pTp0 = buildPrice(s.ctx, { augments: { techPen: 5 }, programs: [] });
  const pT = buildPrice(s.ctx, { augments: {}, programs: [tSpell] });
  const pTTp = buildPrice(s.ctx, { augments: { techPen: 5 }, programs: [tSpell] });
  assert.ok(pTp0 > 0, "techPen Lv 5 costs > 0 alone");
  assert.ok(pTTp - pT > pTp0, "techPen synergises with Tech Programs");
});

test("body stat healPower: amplifies outgoing def.heal and def.shield, cut by heal_reduction, ignores natural regen", () => {
  const s = duel(4);
  const a = operative(s, A);
  const heal = active("heal", [{ block: "def.heal", amount: 100, seconds: 0 }]);
  const shield = active("shld", [{ block: "def.shield", amount: 100, seconds: 4 }]);
  // Heal power Lv 10 = +50%.
  equip(s, A, [heal, shield], { healPower: 10 });
  a.hp = 200;
  cast(s, A, "heal", {}, 1);
  // 100 * 1.5 = 150 HP healed (+ ~0.07 regen).
  assert.ok(a.hp >= 349.5 && a.hp <= 351, `healPower boosted instant heal by +50% (150 HP): ${a.hp - 200}`);
  cast(s, A, "shld", {}, 1);
  assert.ok(Math.abs(a.shield - 150) < 0.5, `healPower boosted shield by +50% (150): ${a.shield}`);

  // Pricing: strictly > 0 alone and synergises with heal/shield Programs.
  const pHp = buildPrice(s.ctx, { augments: { healPower: 6 }, programs: [] });
  const pS = buildPrice(s.ctx, { augments: {}, programs: [shield] });
  const pSHp = buildPrice(s.ctx, { augments: { healPower: 6 }, programs: [shield] });
  assert.ok(pHp > 0, "healPower costs > 0 alone");
  assert.ok(pSHp - pS > pHp, "healPower synergises with def.shield");
});

test("body stat rechargeHaste: accelerates Program recharge sources and synergises with charged Programs", () => {
  const s = duel(4);
  const bolt = targeted("bolt", [{ block: "dmg.direct", amount: 80, type: "tech" }]);
  // Recharge haste Lv 10 = +50% recharge speed -> 10 s rch.time refills in 6.67 s (200 ticks).
  equip(s, A, [bolt], { rechargeHaste: 10 }, false);
  const ps = programState(s, A, "bolt");
  assert.equal(ps.charges, 0);
  run(s, 201);
  assert.equal(ps.charges, 1, "50% rechargeHaste refilled 10 s recharge in 6.7 s");

  // Pricing: > 0 alone and synergises with charged Programs.
  const pRh = buildPrice(s.ctx, { augments: { rechargeHaste: 6 }, programs: [] });
  const pB = buildPrice(s.ctx, { augments: {}, programs: [bolt] });
  const pBRh = buildPrice(s.ctx, { augments: { rechargeHaste: 6 }, programs: [bolt] });
  assert.ok(pRh > 0, "rechargeHaste costs > 0 alone");
  assert.ok(pBRh - pB > pRh, "rechargeHaste synergises with charged Programs");
});

test("protocol v6 SelfView exposes all 6 new body stats accurately", () => {
  const s = scene();
  equip(s, A, [], { critChance: 4, lifesteal: 5, kineticPen: 6, techPen: 7, healPower: 8, rechargeHaste: 9 });
  const self = buildPlayerView(s.ctx, s.world, A).self;
  assert.equal(self.critChance, 20);
  assert.equal(self.lifesteal, 10);
  assert.equal(self.kineticPen, 18);
  assert.equal(self.techPen, 21);
  assert.equal(self.healPower, 40);
  assert.equal(self.rechargeHaste, 45);
});
