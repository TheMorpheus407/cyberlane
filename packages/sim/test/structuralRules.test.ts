// Regression and searching tests for the six structural rules (Feedback, Uptime, Scaling, Target Classes,
// Unified Sell Lock, Full-Build Copy).
import assert from "node:assert/strict";
import { test } from "node:test";
import type { ProgramDef } from "../src/index.ts";
import {
  BLOCKS,
  DEFAULT_CATALOGUE,
  MAX_BUILD_SCALE_PARTS,
  MAX_PARAM_SCALE_PARTS,
  TEAM_B,
  TEAM_NEUTRAL,
  UPTIME_RULES,
  buildCatalogue,
  buildPlayerView,
  buildPrice,
  checkBuild,
  commitBuild,
  compileProgram,
  createDrone,
  findStep,
  hashWorld,
  observedUptimeTicks,
  programSellLockUntil,
  reservedAugments,
} from "../src/index.ts";
import { operative, place, run, scene, seconds } from "./helpers.ts";
import { A, B, active, cast, duel, equip, recharge } from "./programs.ts";

const rch = (seconds: number, max = 1) => ({ block: "act.charges", max, sources: [{ block: "rch.time", seconds }] });

// ---- Structural Rule 1: Feedback (base-stat-only scaling & Augment-only Compute) ----

test("rule 1 (Feedback): Compute is Augment-only and scaling never reads buffs or debuffs", () => {
  const s = duel();
  for (const [label, def] of [
    ["st.buff compute", active("bc", [{ block: "del.self", effects: [{ block: "st.buff", stat: "compute", amount: 50, seconds: 5 }] }])],
    ["st.debuff compute", active("dc", [{ block: "del.target_enemy", range: 8, effects: [{ block: "st.debuff", stat: "compute", amount: 50, seconds: 5 }] }])],
    ["st.steal compute", active("sc", [{ block: "del.target_enemy", range: 8, effects: [{ block: "st.steal", stat: "compute", pct: 0.2, flat: 20, seconds: 5 }] }])],
    ["frm.stance compute", active("fc", [{ block: "del.self", effects: [{ block: "frm.stance", gainStat: "compute", gainAmount: 50, tradeStat: "plating", tradeAmount: 20, seconds: 5 }] }])],
  ] as [string, ProgramDef][]) {
    const r = compileProgram(def, BLOCKS, s.ctx.rules.programs);
    assert.equal(r.ok, false, `${label} must be rejected`);
  }

  // Self-scaling periodic weaponPower buff must NOT compound across ticks (reads purchased base WP only).
  const a = operative(s, A);
  const b = operative(s, B);
  place(s, a, 38, 20);
  place(s, b, 42, 20);
  const baseWp = a.baseAtkDamage;
  const selfBuf: ProgramDef = {
    id: "wp_loop",
    root: {
      block: "act.passive",
      trigger: {
        block: "trg.periodic",
        seconds: 1,
        effects: [{ block: "del.self", effects: [{ block: "st.buff", stat: "weaponPower", amount: 20, seconds: 4, scale: { amount: { weaponPower: 0.5 } } }] }],
      },
    },
  };
  const scaledNuke = active("wp_nuke", [{ block: "del.target_enemy", range: 10, effects: [{ block: "dmg.direct", type: "override", amount: { flat: 10, weaponPower: 1 } }] }]);
  equip(s, A, [selfBuf, scaledNuke]);
  run(s, 30 * 10);
  // Maximum buff from baseWp: 20 + min(20*1.5, 0.5*baseWp) -> never compounds to +1000!
  assert.ok(a.atkDamage < baseWp + 120, `weaponPower buff must not compound: got ${a.atkDamage} (base ${baseWp})`);

  // Timed buff must NOT inflate scaled nuke damage (nuke reads baseAttackDamage only).
  const hpBefore = b.hp;
  cast(s, A, "wp_nuke", { target: b }, 1);
  run(s, 10);
  const dealt = hpBefore - b.hp;
  assert.ok(Math.abs(dealt - (10 + baseWp)) < 1.5, `scaled nuke must read purchased base WP (${10 + baseWp}), dealt ${dealt}`);
});

test("rule 1 (Feedback / run-04): rch.hit cannot self-recharge, ping-pong, or multi-fill from one AoE cast", () => {
  const s = duel();
  const a = operative(s, A);
  const b = operative(s, B);
  place(s, a, 38, 20);
  place(s, b, 42, 20);
  for (let i = 0; i < 4; i++) createDrone(s.ctx, s.world, TEAM_B, 0, "melee", 42 + i * 0.4, 20);

  const aoeSelfLoop: ProgramDef = active(
    "aoe_a",
    [{ block: "del.circle", range: 10, radius: 4, delay: 0, affects: ["operative", "drone", "neutral"], effects: [{ block: "dmg.direct", amount: 20 }] }],
    { charges: { block: "act.charges", max: 2, sources: [{ block: "rch.hit", count: 2, classes: ["enemyOperative", "enemyDrone"], with: "any" }] } },
  );
  const aoePingPong: ProgramDef = active(
    "aoe_b",
    [{ block: "del.circle", range: 10, radius: 4, delay: 0, affects: ["operative", "drone", "neutral"], effects: [{ block: "dmg.direct", amount: 20 }] }],
    { charges: { block: "act.charges", max: 2, sources: [{ block: "rch.hit", count: 2, classes: ["enemyOperative", "enemyDrone"], with: "program" }] } },
  );
  const timedAoe: ProgramDef = active(
    "timed_aoe",
    [{ block: "del.circle", range: 10, radius: 4, delay: 0, affects: ["operative", "drone", "neutral"], effects: [{ block: "dmg.direct", amount: 20 }] }],
    { charges: rch(10) },
  );
  equip(s, A, [aoeSelfLoop, aoePingPong, timedAoe]);
  const psA = s.world.players[A].programs.find((p) => p.prog.id === "aoe_a")!;
  const psB = s.world.players[A].programs.find((p) => p.prog.id === "aoe_b")!;
  psA.charges = 1;
  psA.fill = 0;
  psB.charges = 0;
  psB.fill = 0;
  // Casting aoe_a into 5 targets must give 0 fill to both aoe_a (self) and aoe_b (ping-pong).
  cast(s, A, "aoe_a", { x: 42, y: 20 }, 5);
  assert.equal(psA.charges + psA.fill, 0, "aoe_a must not self-recharge on its own AoE hits");
  assert.equal(psB.charges + psB.fill, 0, "aoe_a must not ping-pong-recharge aoe_b");
  // Casting timed_aoe (no rch.hit) into 5 targets gives AT MOST 1 hit (= 0.5 charge) to each rch.hit Program.
  cast(s, A, "timed_aoe", { x: 42, y: 20 }, 5);
  assert.ok(Math.abs(psA.charges + psA.fill - 0.5) < 1e-6, `timed_aoe AoE gives 1 hit (0.5 charge) to aoe_a, got ${psA.charges + psA.fill}`);
  assert.ok(Math.abs(psB.charges + psB.fill - 0.5) < 1e-6, `timed_aoe AoE gives 1 hit (0.5 charge) to aoe_b, got ${psB.charges + psB.fill}`);
});

test("rule 1 (Feedback / run-06): rch.damage_taken excludes shields and caps rolling 60 s credit; frm.stance never subsidises Integrity", () => {
  const s = duel();
  const a = operative(s, A);
  const b = operative(s, B);
  place(s, a, 38, 20);
  place(s, b, 42, 20);

  const loopProg: ProgramDef = active(
    "loop_def",
    [{ block: "def.shield", amount: 250, seconds: 5 }, { block: "def.heal", amount: 250, seconds: 0 }],
    { charges: { block: "act.charges", max: 1, sources: [{ block: "rch.damage_taken", amount: 200, classes: ["enemyOperative"] }] } },
  );
  const pokeB: ProgramDef = active(
    "poke_b",
    [{ block: "del.target_enemy", range: 10, effects: [{ block: "dmg.direct", type: "override", amount: 200 }] }],
    { charges: rch(0.5, 10) },
  );
  equip(s, A, [loopProg]);
  equip(s, B, [pokeB]);
  const psA = s.world.players[A].programs.find((p) => p.prog.id === "loop_def")!;
  psA.charges = 1;
  psA.fill = 0;

  // Cast shield, then take 200 override damage fully absorbed by the shield -> 0 fill.
  cast(s, A, "loop_def", {}, 2);
  assert.equal(psA.charges + psA.fill, 0);
  cast(s, B, "poke_b", { target: a }, 2);
  assert.equal(psA.charges + psA.fill, 0, "shield-absorbed damage must never recharge rch.damage_taken");

  // Expire shield, then simulate repeated 200-dmg hits with heals back to full: rolling 60 s credit caps at 1.25 * maxHp (750 HP -> 3.75 charges max).
  run(s, 30 * 6);
  let totalCharges = 0;
  for (let i = 0; i < 8; i++) {
    a.hp = a.maxHp;
    s.world.players[B].programs[0].charges = 5;
    cast(s, B, "poke_b", { target: a }, 2);
    if (psA.charges >= 1) {
      totalCharges += psA.charges;
      psA.charges = 0;
    }
  }
  const totalFill = totalCharges + psA.fill;
  assert.ok(totalFill <= (a.maxHp * 0.35) / 200 + 1e-6, `damage_taken burst credit must cap at 0.35 * maxHp / 15s (${(a.maxHp * 0.35) / 200} charges), got ${totalFill}`);

  // frm.stance trading Plating must not become cheaper when Integrity Augments are bought.
  const stance: ProgramDef = active("st", [{ block: "frm.stance", gainStat: "weaponPower", gainAmount: 60, tradeStat: "plating", tradeAmount: 20, seconds: 6 }]);
  const p0 = buildPrice(s.ctx, { augments: {}, programs: [stance] });
  const p4 = buildPrice(s.ctx, { augments: { integrity: 4 }, programs: [stance] }) - buildPrice(s.ctx, { augments: { integrity: 4 }, programs: [] });
  // p4 is the difference of two whole-Credit totals, so rounding alone can take one Credit off it.
  assert.ok(p4 >= p0 - 1, `buying Integrity must not subsidise frm.stance (${p4} vs ${p0})`);
});

test("rule 1 (Feedback / run-07): multi-target deliveries never fan out stacked zones or repeated nested nova hits; timed haste scales with EHP", () => {
  const s = duel();
  const a = operative(s, A);
  const b = operative(s, B);
  place(s, a, 38, 20);
  place(s, b, 42, 20);
  for (let i = 0; i < 4; i++) createDrone(s.ctx, s.world, TEAM_B, 0, "melee", 42 + i * 0.3, 20);

  const circleZone: ProgramDef = active("cz", [
    {
      block: "del.circle",
      range: 8,
      radius: 5,
      delay: 0,
      affects: ["operative", "drone", "neutral"],
      effects: [{ block: "wld.zone", radius: 5, seconds: 3, interval: 0.5, affects: ["operative", "drone", "neutral"], effects: [{ block: "dmg.direct", type: "override", amount: 10 }] }],
    },
  ]);
  const circleNova: ProgramDef = active("cn", [
    {
      block: "del.circle",
      range: 8,
      radius: 5,
      delay: 0,
      affects: ["operative", "drone", "neutral"],
      effects: [{ block: "del.nova", radius: 5, affects: ["operative", "drone", "neutral"], effects: [{ block: "dmg.direct", type: "override", amount: 25 }] }],
    },
  ]);
  equip(s, A, [circleZone, circleNova]);
  cast(s, A, "cz", { x: 42, y: 20 }, 2);
  const liveZones = s.world.entities.filter((e) => e.kind === "zone" && !e.removed && e.subtype === "zone");
  assert.equal(liveZones.length, 1, `del.circle[wld.zone] must spawn at most 1 zone per activation, got ${liveZones.length}`);

  const hpBefore = b.hp;
  cast(s, A, "cn", { x: 42, y: 20 }, 2);
  const dealt = hpBefore - b.hp;
  assert.ok(Math.abs(dealt - 25) < 1.5, `del.circle[del.nova] must hit target once (25 dmg), dealt ${dealt}`);

  // High-uptime timed mob.haste must scale up with Integrity/EHP (not stay flat at 500 Cr).
  const fastHaste: ProgramDef = active("fh", [{ block: "mob.haste", pct: 0.55, seconds: 4 }], { charges: rch(5) });
  const hBase = buildPrice(s.ctx, { augments: {}, programs: [fastHaste] });
  const hTank = buildPrice(s.ctx, { augments: { integrity: 4 }, programs: [fastHaste] }) - buildPrice(s.ctx, { augments: { integrity: 4 }, programs: [] });
  assert.ok(hBase > 1200 && hTank > hBase * 1.6, `high-uptime mob.haste must scale with EHP (${hBase} -> ${hTank})`);
});

test("rule 1 (Feedback / run-08): delayed del.circle[wld.zone] keeps persistent ground pricing, timed steroids price fight uptime, low-cadence Integrity cost stays bounded", () => {
  const s = duel();
  const rootZone = { block: "wld.zone", radius: 2.5, seconds: 2.8, interval: 1, affects: ["operative", "drone", "neutral"], effects: [{ block: "cc.root", seconds: 0.2 }] };
  const delayedCircleZone: ProgramDef = active("dcz", [
    { block: "del.circle", range: 14, radius: 2.5, delay: 0.6, affects: ["operative", "drone", "neutral"], effects: [rootZone] },
  ], { castTime: 0.4, charges: rch(12) });
  const instantCircleZone: ProgramDef = active("icz", [
    { block: "del.circle", range: 14, radius: 2.5, delay: 0, affects: ["operative", "drone", "neutral"], atPoint: [rootZone] },
  ], { charges: rch(12) });
  const delayedPrice = buildPrice(s.ctx, { augments: { weapon: 3 }, programs: [delayedCircleZone] }) - buildPrice(s.ctx, { augments: { weapon: 3 }, programs: [] });
  const instantPrice = buildPrice(s.ctx, { augments: { weapon: 3 }, programs: [instantCircleZone] }) - buildPrice(s.ctx, { augments: { weapon: 3 }, programs: [] });
  assert.ok(delayedPrice >= instantPrice * 0.45, `delayed circle[wld.zone] must not collapse under triple discount (${delayedPrice} vs ${instantPrice})`);

  // Timed fireRate steroid on a 23.5s fight cooldown must pay honest fight uptime (>= 20% of standing).
  const frBuff: ProgramDef = active("frb", [{ block: "st.buff", stat: "fireRate", amount: 0.8, seconds: 3.5 }], { charges: rch(23.5) });
  const frStand: ProgramDef = { id: "frs", root: { block: "act.passive", standing: [{ block: "st.buff", stat: "fireRate", amount: 0.8 }] } };
  const bAugs = { weapon: 2, fireRate: 1, lifesteal: 1 };
  const baseAugs = buildPrice(s.ctx, { augments: bAugs, programs: [] });
  const timedFr = buildPrice(s.ctx, { augments: bAugs, programs: [frBuff] }) - baseAugs;
  const standFr = buildPrice(s.ctx, { augments: bAugs, programs: [frStand] }) - baseAugs;
  assert.ok(timedFr >= standFr * 0.22, `3.5s/23.5s fireRate steroid must pay fight share (${timedFr} vs standing ${standFr})`);

  // Low-cadence blink with 50 Integrity cost must not get a 40% discount from free passive regen.
  const freeBlink: ProgramDef = active("fb", [{ block: "mob.blink", distance: 5.5 }], { charges: { block: "act.charges", max: 1, sources: [{ block: "rch.distance", metres: 125 }] } });
  const hpBlink: ProgramDef = active("hb", [{ block: "mob.blink", distance: 5.5 }], { charges: { block: "act.charges", max: 1, sources: [{ block: "rch.distance", metres: 125 }] }, cost: { block: "res.cost", integrity: 50 } });
  const freeP = buildPrice(s.ctx, { augments: {}, programs: [freeBlink] });
  const hpP = buildPrice(s.ctx, { augments: {}, programs: [hpBlink] });
  assert.ok(hpP >= freeP * 0.72, `low-cadence 50 HP blink cost must not discount >28% (${hpP} vs ${freeP})`);
});

test("rule 1 (Feedback / run-09): self-silencing Programs never mutually subsidise each other and short combat steroids retain front-loaded fight value", () => {
  const s = duel();
  const mkSil = (id: string): ProgramDef =>
    active(id, [
      { block: "def.heal", amount: { flat: 70, maxIntegrity: 0.1 }, seconds: 0 },
      { block: "st.buff", stat: "fireRate", amount: 0.8, seconds: 2.35 },
      { block: "del.self", effects: [{ block: "cc.silence", seconds: 4 }] },
    ], { charges: rch(23.5), cost: { block: "res.cost", energy: 50 } });
  const mkPlain = (id: string): ProgramDef =>
    active(id, [
      { block: "def.heal", amount: { flat: 70, maxIntegrity: 0.1 }, seconds: 0 },
      { block: "st.buff", stat: "fireRate", amount: 0.8, seconds: 2.35 },
    ], { charges: rch(23.5), cost: { block: "res.cost", energy: 50 } });
  const augs = { weapon: 2, firewall: 1, plating: 1, mobility: 1, integrity: 1, lifesteal: 1 };
  const dblSil = buildPrice(s.ctx, { augments: augs, programs: [mkSil("p1"), mkSil("p2")] });
  const dblPlain = buildPrice(s.ctx, { augments: augs, programs: [mkPlain("p1"), mkPlain("p2")] });
  assert.equal(dblSil, dblPlain, `two self-silencing Programs must never mutually subsidise (${dblSil} vs ${dblPlain})`);

  const trpSil = buildPrice(s.ctx, { augments: augs, programs: [mkSil("p1"), mkSil("p2"), mkSil("p3")] });
  const trpPlain = buildPrice(s.ctx, { augments: augs, programs: [mkPlain("p1"), mkPlain("p2"), mkPlain("p3")] });
  assert.equal(trpSil, trpPlain, `three self-silencing Programs must never mutually subsidise (${trpSil} vs ${trpPlain})`);

  // Short 2.35 s fireRate steroid must retain strong front-loaded fight value (>= 22% of standing).
  const fr235 = active("fr235", [{ block: "st.buff", stat: "fireRate", amount: 0.8, seconds: 2.35 }], { charges: rch(23.5) });
  const frStand: ProgramDef = { id: "frs", root: { block: "act.passive", standing: [{ block: "st.buff", stat: "fireRate", amount: 0.8 }] } };
  const baseA = buildPrice(s.ctx, { augments: augs, programs: [] });
  const p235 = buildPrice(s.ctx, { augments: augs, programs: [fr235] }) - baseA;
  const pStand = buildPrice(s.ctx, { augments: augs, programs: [frStand] }) - baseA;
  assert.ok(p235 >= pStand * 0.22, `2.35s/23.5s fireRate steroid must pay front-loaded fight share (${p235} vs standing ${pStand})`);
});

test("rule 1 (Feedback / run-10): wide fast-CD piercing wave-clear scales with width, falloff, and lane cadence; wld.pickup never heavily discounts self-heals", () => {
  const s = duel();
  const widePierce: ProgramDef = active("wp", [
    { block: "del.line", range: 9.5, width: 3.1, speed: 17, affects: ["operative", "drone", "neutral"], hit: { block: "hit.pierce", max: 6, falloff: 1 }, onHit: [{ block: "dmg.direct", amount: { flat: 109, compute: 0.7 }, type: "kinetic" }] },
  ], { charges: rch(6), cost: { block: "res.cost", bandwidth: 40 } });
  const narrowFalloff: ProgramDef = active("nf", [
    { block: "del.line", range: 9.5, width: 1.4, speed: 17, affects: ["operative", "drone", "neutral"], hit: { block: "hit.pierce", max: 6, falloff: 0.8 }, onHit: [{ block: "dmg.direct", amount: { flat: 109, compute: 0.7 }, type: "kinetic" }] },
  ], { charges: rch(6), cost: { block: "res.cost", bandwidth: 40 } });
  const wpPrice = buildPrice(s.ctx, { augments: {}, programs: [widePierce] });
  const nfPrice = buildPrice(s.ctx, { augments: {}, programs: [narrowFalloff] });
  assert.ok(wpPrice > nfPrice * 1.5, `3.1m zero-falloff piercing beam must cost >1.5x narrow falloff beam (${wpPrice} vs ${nfPrice})`);

  // Dropping a heal pickup at own feet must not slash heal price by 60%.
  const directHeal: ProgramDef = active("dh", [{ block: "def.heal", amount: 120, seconds: 0 }], { charges: rch(9.5) });
  const pickupHeal: ProgramDef = active("ph", [{ block: "wld.pickup", range: 2, radius: 1.5, seconds: 10, who: "ally", onPickup: [{ block: "def.heal", amount: 120, seconds: 0 }] }], { charges: rch(9.5) });
  const dhP = buildPrice(s.ctx, { augments: {}, programs: [directHeal] });
  const phP = buildPrice(s.ctx, { augments: {}, programs: [pickupHeal] });
  assert.ok(phP >= dhP * 0.9, `wld.pickup(ally) self-heal must stay >=90% of direct self-heal (${phP} vs ${dhP})`);
});

test("rule 1 (Feedback / run-11): del.circle.atPoint[wld.zone] matches instant effects pricing even with tiny outer radius, and HoT discount stays bounded", () => {
  const s = duel();
  const z = { block: "wld.zone", radius: 4.5, seconds: 2.5, interval: 0.5, affects: ["operative", "drone", "neutral"], effects: [{ block: "dmg.direct", amount: 25 }, { block: "cc.slow", pct: 0.25, seconds: 0.75 }] };
  const inEffects = active("ze", [{ block: "del.circle", range: 7.5, radius: 4.5, delay: 0, affects: ["operative", "drone", "neutral"], effects: [z] }], { castTime: 0.2, charges: rch(7.5, 2) });
  const inAtPoint = active("zp", [{ block: "del.circle", range: 7.5, radius: 4.5, delay: 0, affects: ["operative", "drone", "neutral"], atPoint: [z] }], { castTime: 0.2, charges: rch(7.5, 2) });
  const tinyOuter = active("zt", [{ block: "del.circle", range: 7.5, radius: 0.5, delay: 0, affects: ["operative", "drone", "neutral"], atPoint: [z] }], { castTime: 0.2, charges: rch(7.5, 2) });
  const pEff = buildPrice(s.ctx, { augments: {}, programs: [inEffects] });
  const pPt = buildPrice(s.ctx, { augments: {}, programs: [inAtPoint] });
  const pTiny = buildPrice(s.ctx, { augments: {}, programs: [tinyOuter] });
  // In 1v1 (teamSize=1), atPoint matches effects (both spawn 1 zone); in 4v4, atPoint still prices full 4.5m instant area.
  assert.ok(pPt >= 2500 && pEff >= pPt, `atPoint[wld.zone] must pay full instant 4.5m area (${pPt} vs effects ${pEff})`);
  assert.ok(pTiny >= pPt * 0.95, `shrinking del.circle radius below child wld.zone radius must not discount (${pTiny} vs ${pPt})`);

  // Long HoT duration must never collapse below 80% of instant heal price.
  const inst = buildPrice(s.ctx, { augments: {}, programs: [active("hi", [{ block: "def.heal", amount: 120, seconds: 0 }])] });
  const hot6 = buildPrice(s.ctx, { augments: {}, programs: [active("h6", [{ block: "def.heal", amount: 120, seconds: 6.5 }])] });
  assert.ok(hot6 >= inst * 0.85, `6.5s HoT must stay >=85% of instant heal (${hot6} vs ${inst})`);
});

test("rule 1 (Feedback): an always-on recharge boost still speeds an accelerator, a cast's boost does not, and adding an accelerator beside OVERCLOCK never pays", () => {
  const s = duel();
  // OVERCLOCK as the catalogue sells it; an accelerator (a recharge boost on its own cast) and a plain heal, both on 10 s.
  const overclock: ProgramDef = { id: "oc", root: { block: "act.passive", standing: [{ block: "st.boost", stat: "recharge", amount: 0.2 }] } };
  const accel = active("acc", [{ block: "del.self", effects: [{ block: "st.boost", stat: "recharge", amount: 0.25, seconds: 4 }] }], { charges: rch(10) });
  const plain = active("pl", [{ block: "def.heal", amount: 50, seconds: 0 }], { charges: rch(10) });
  equip(s, A, [accel, plain, overclock]);
  const acc = s.world.players[A].programs.find((p) => p.prog.id === "acc")!;
  const pl = s.world.players[A].programs.find((p) => p.prog.id === "pl")!;
  acc.charges = 0;
  acc.fill = 0;
  pl.charges = 0;
  pl.fill = 0;
  run(s, seconds(s, 5));
  // The always-on +20 % reaches the accelerator as it reaches the plain Program: 1.2 x 5 s / 10 s each.
  assert.ok(Math.abs(acc.fill - pl.fill) < 1e-9, `the accelerator fills like the plain Program (${acc.fill} vs ${pl.fill})`);
  assert.ok(Math.abs(pl.fill - 0.6) < 0.01, `both fill 1.2 x 5 / 10 (${pl.fill})`);

  // The accelerator's own cast boost (+25 % for 4 s) speeds the plain Program and not the accelerator itself.
  acc.charges = 1;
  acc.fill = 0;
  cast(s, A, "acc", {}, 0);
  pl.charges = 0;
  pl.fill = 0;
  const accFrom = acc.fill;
  run(s, seconds(s, 2));
  const accGain = acc.fill - accFrom;
  assert.ok(Math.abs(accGain - 0.24) < 0.01, `the accelerator: 1.2 x 2 / 10 (${accGain})`);
  assert.ok(Math.abs(pl.fill - 0.29) < 0.015, `the plain Program: 1.45 x 2 / 10 (${pl.fill})`);

  // The shop: Recharge boost or Recharge refund added to Holo Brush beside OVERCLOCK costs Credits (it paid 43 back).
  const brush = DEFAULT_CATALOGUE.programs.find((p) => p.id === "brush")!.def;
  const oc = DEFAULT_CATALOGUE.programs.find((p) => p.id === "overclock")!.def;
  for (const add of ["st.boost.recharge", "cd.reduce"]) {
    const step = findStep(s.ctx.pricing, { augments: { weapon: 1, fireRate: 1 }, programs: [brush, oc] }, `prog:brush:root:do:add:${add}`, DEFAULT_CATALOGUE);
    assert.ok(step !== null && step.cost >= 1 && step.refund === 0, `adding ${add} to Holo Brush beside OVERCLOCK costs (${step?.cost}, refund ${step?.refund})`);
  }
});

// ---- Structural Rule 2: Uptime (hard rolling-window ceilings across all 6 protected buckets) ----

test("rule 2 (Uptime): rolling-window ceilings cap immunity, stealth, true_sight, damage_reduction, and CC", () => {
  const s = duel();
  const a = operative(s, A);
  const b = operative(s, B);
  place(s, a, 38, 20);
  place(s, b, 42, 20);
  const hz = s.ctx.rules.tickRate;

  // Standing/toggle damage_reduction is rejected structurally.
  const standingDr: ProgramDef = { id: "sdr", root: { block: "act.passive", standing: [{ block: "del.self", effects: [{ block: "def.damage_reduction", pct: 0.3, flat: 10 }] }] } };
  assert.equal(compileProgram(standingDr, BLOCKS, s.ctx.rules.programs).ok, false, "standing damage_reduction must be rejected");

  // Permanent true_sight via del.delay(repeat) or active rch.time <= duration is rejected.
  const delayTs = active("dts", [{ block: "del.delay", seconds: 2, repeat: 5, then: [{ block: "del.self", effects: [{ block: "vis.true_sight", radius: 10, seconds: 2 }] }] }], { charges: rch(8) });
  assert.equal(compileProgram(delayTs, BLOCKS, s.ctx.rules.programs).ok, false, "delay-repeated permanent true_sight must be rejected");
  const loopTs = active("lts", [{ block: "del.self", effects: [{ block: "vis.true_sight", radius: 10, seconds: 6 }] }], { charges: rch(5) });
  assert.equal(compileProgram(loopTs, BLOCKS, s.ctx.rules.programs).ok, false, "active true_sight with recharge <= duration must be rejected");

  // Multi-Program rotating sources attempting 100% uptime on immunity, stealth, true_sight, damage_reduction, and CC.
  const kit: ProgramDef[] = [
    active("imm1", [{ block: "del.self", effects: [{ block: "def.invulnerable", seconds: 2.5 }] }], { charges: rch(1) }),
    active("imm2", [{ block: "del.self", effects: [{ block: "def.stasis", seconds: 2.5 }] }], { charges: rch(1) }),
    active("stl1", [{ block: "del.self", effects: [{ block: "vis.stealth", seconds: 3 }] }], { charges: rch(1) }),
    active("stl2", [{ block: "del.self", effects: [{ block: "vis.stealth", seconds: 3 }] }], { charges: rch(1) }),
    active("ts1", [{ block: "del.self", effects: [{ block: "vis.true_sight", radius: 10, seconds: 4 }] }], { charges: rch(5) }),
    active("ts2", [{ block: "del.self", effects: [{ block: "vis.true_sight", radius: 10, seconds: 4 }] }], { charges: rch(5) }),
    active("dr1", [{ block: "del.self", effects: [{ block: "def.damage_reduction", pct: 0.4, flat: 20, seconds: 4 }] }], { charges: rch(1) }),
    active("dr2", [{ block: "del.self", effects: [{ block: "def.damage_reduction", pct: 0.4, flat: 20, seconds: 4 }] }], { charges: rch(1) }),
    active("cc1", [{ block: "del.target_enemy", range: 10, effects: [{ block: "cc.stun", seconds: 2 }] }], { charges: rch(1) }),
    active("cc2", [{ block: "del.target_enemy", range: 10, effects: [{ block: "cc.root", seconds: 2 }] }], { charges: rch(1) }),
  ];
  s.world.players[A].credits = 1_000_000_000;
  const spawnA = s.ctx.map.bases.find((base) => base.team === "A")!;
  place(s, a, spawnA.x, spawnA.y);
  assert.equal(commitBuild(s.ctx, s.world, A, { augments: {}, programs: kit }).ok, true, "10-Program uptime kit commits");
  recharge(s, A);
  place(s, a, 38, 20);
  b.maxHp = 10_000;
  b.hp = 10_000;
  run(s, 3);

  const names = ["imm1", "imm2", "stl1", "stl2", "ts1", "ts2", "dr1", "dr2", "cc1", "cc2"];
  for (let sec = 0; sec < 25; sec++) {
    for (const id of names) {
      cast(s, A, id, id.startsWith("cc") ? { target: b } : {}, 0);
      run(s, 3);
    }
    const tick = s.world.tick;
    for (const bucket of ["immunity", "stealth", "true_sight", "damage_reduction", "cc_dealt"] as const) {
      const rule = UPTIME_RULES[bucket];
      const obs = observedUptimeTicks(a, bucket, tick, hz);
      const maxTicks = Math.round(rule.maxShare * rule.windowSeconds * hz);
      assert.ok(obs <= maxTicks + 1, `${bucket} exceeded ceiling: ${obs} > ${maxTicks} ticks`);
    }
    const ccRecvRule = UPTIME_RULES.cc_received;
    const ccRecv = observedUptimeTicks(b, "cc_received", tick, hz);
    const maxRecv = Math.round(ccRecvRule.maxShare * ccRecvRule.windowSeconds * hz);
    assert.ok(ccRecv <= maxRecv + 1, `cc_received exceeded ceiling: ${ccRecv} > ${maxRecv} ticks`);
  }
});

// ---- Structural Rule 3: Scaling relative caps and 3-per-param / 24-per-build budget ----

test("rule 3 (Scaling): enforces 3-per-param, 24-per-build scaling budget, and relative parameter caps", () => {
  const s = scene();
  // 4 scaling stats on one Amount rejected.
  const fourAmt = active("four_amt", [{ block: "del.target_enemy", range: 8, effects: [{ block: "dmg.direct", amount: { flat: 20, compute: 0.2, weaponPower: 0.2, plating: 0.2, firewall: 0.2 } }] }]);
  assert.equal(compileProgram(fourAmt, BLOCKS, s.ctx.rules.programs).ok, false, `Amount with > ${MAX_PARAM_SCALE_PARTS} stats must be rejected`);

  // 4 scaling stats on one numeric param rejected.
  const fourParam = active("four_p", [{ block: "del.target_enemy", range: 8, effects: [{ block: "cc.slow", pct: 0.2, seconds: 2, scale: { seconds: { compute: 0.01, weaponPower: 0.01, plating: 0.01, firewall: 0.01 } } }] }]);
  assert.equal(compileProgram(fourParam, BLOCKS, s.ctx.rules.programs).ok, false, `param with > ${MAX_PARAM_SCALE_PARTS} stats must be rejected`);

  // 25+ scaling parts across 9 Programs rejected by checkBuild (limit = 24).
  const progs = Array.from({ length: 9 }, (_, i) =>
    compileProgram(
      active(`p${i}`, [{ block: "del.target_enemy", range: 8, effects: [{ block: "dmg.direct", amount: { flat: 20, compute: 0.2, weaponPower: 0.2, maxIntegrity: 0.02 } }] }]),
      BLOCKS,
      s.ctx.rules.programs,
    ).program!,
  );
  assert.equal(progs.length, 9);
  assert.ok(checkBuild(progs.slice(0, 8), s.ctx.rules.programs).length === 0, "24 scale parts is legal");
  assert.ok(checkBuild(progs, s.ctx.rules.programs).length > 0, `27 scale parts (> ${MAX_BUILD_SCALE_PARTS}) must be rejected`);
});

// ---- Structural Rule 4: Target classes & Objective immunities ----

test("rule 4 (Target classes): neutral/drone effects keep full price and Pit/Marching Wreckers resist abuse", () => {
  const s = duel();
  const opExec = active("oe", [{ block: "del.target_enemy", range: 8, affects: ["operative"], effects: [{ block: "dmg.execute", threshold: 0.25 }] }]);
  const neuExec = active("ne", [{ block: "del.target_enemy", range: 8, affects: ["neutral"], effects: [{ block: "dmg.execute", threshold: 0.25 }] }]);
  const opPrice = buildPrice(s.ctx, { augments: {}, programs: [opExec] });
  const neuPrice = buildPrice(s.ctx, { augments: {}, programs: [neuExec] });
  assert.ok(neuPrice >= opPrice, `neutral execute must not be cheaper than operative execute (${neuPrice} vs ${opPrice})`);

  // Pit Boss Wrecker (campId < 0) immune to execute, stun, pull, banish, swap.
  const a = operative(s, A);
  const boss = createDrone(s.ctx, s.world, TEAM_B, 0, "siege", 42, 20);
  boss.subtype = "wrecker";
  boss.team = TEAM_NEUTRAL;
  boss.kind = "neutral";
  boss.campId = -1;
  boss.maxHp = 4000;
  boss.hp = 400; // 10% HP (below 25% execute threshold!)
  boss.baseRegen = 0;
  boss.regen = 0;
  place(s, a, 38, 20);
  equip(s, A, [
    active("ex", [{ block: "del.target_enemy", range: 10, affects: ["neutral"], effects: [{ block: "dmg.execute", threshold: 0.25 }] }]),
    active("cc", [{ block: "del.target_enemy", range: 10, affects: ["neutral"], effects: [{ block: "cc.stun", seconds: 2 }, { block: "cc.pull", distance: 6 }, { block: "cc.banish", seconds: 2 }] }]),
  ]);
  const bx0 = boss.x;
  cast(s, A, "ex", { target: boss }, 0);
  cast(s, A, "cc", { target: boss }, 1);
  run(s, 15);
  assert.ok(boss.alive && boss.hp >= 350, `Pit Boss Wrecker must be immune to execute (alive=${boss.alive}, hp=${boss.hp})`);
  assert.equal((boss.cc & 1) !== 0, false, "Pit Boss Wrecker must be immune to stun/banish");
  assert.ok(Math.abs(boss.x - bx0) < 0.01, "Pit Boss Wrecker must be immune to pull");
});

// ---- Structural Rule 5: Unified sell lock ----

test("rule 5 (Sell lock): locks dependent Augments, blocks enum morphing, locks in-base passives, allows unrelated sales", () => {
  const s = duel(5, { balance: { credits: { usedProgramLockSeconds: 45 } } });
  const a = operative(s, A);
  const b = operative(s, B);
  s.world.players[A].credits = 500_000;
  const spawnA = s.ctx.map.bases.find((base) => base.team === "A")!;
  place(s, a, spawnA.x, spawnA.y);
  place(s, b, spawnA.x + 4, spawnA.y);

  const nuke = active("cn", [{ block: "del.target_enemy", range: 10, effects: [{ block: "dmg.direct", type: "tech", amount: { flat: 30, compute: 1.5 } }] }]);
  const baseBattery: ProgramDef = { id: "bat", root: { block: "act.passive", standing: [{ block: "del.self", effects: [{ block: "st.boost", stat: "recharge", amount: 0.3 }] }] } };
  const c0 = commitBuild(s.ctx, s.world, A, { augments: { compute: 10, weapon: 5 }, programs: [nuke, baseBattery] });
  assert.equal(c0.ok, true);
  recharge(s, A);
  place(s, a, 38, 20);
  place(s, b, 42, 20);
  run(s, 3);

  // Cast `cn` -> locks `cn`, triggers `bat` recharge boost lock when recharging!
  cast(s, A, "cn", { target: b }, 1);
  run(s, 10);
  place(s, a, spawnA.x, spawnA.y);

  const locks = programSellLockUntil(s.world, A);
  assert.ok((locks.get("cn") ?? 0) > s.world.tick, "cast Program must be sell-locked");
  assert.ok((locks.get("bat") ?? 0) > s.world.tick, "standing recharge boost acting on recharge must be sell-locked");
  assert.ok((reservedAugments(s.world, A, {}).compute ?? 0) >= 10, "dependent Augment compute must be reserved");

  // cannot sell `compute` Augment while `cn` is locked.
  const sellDep = commitBuild(s.ctx, s.world, A, { augments: { compute: 0, weapon: 5 }, programs: [nuke, baseBattery] });
  assert.equal(sellDep.ok, false, "selling dependent Augment during 45s lock must fail");

  // CAN sell unrelated unlocked `weapon` Augment atomically while `cn` is locked!
  const sellUnrel = commitBuild(s.ctx, s.world, A, { augments: { compute: 10, weapon: 0 }, programs: [nuke, baseBattery] });
  assert.equal(sellUnrel.ok, true, "selling unrelated unlocked Augment must succeed atomically");

  // cannot morph `cn` by swapping damage type enum (`tech` -> `kinetic`) while locked.
  const morphed = active("cn", [{ block: "del.target_enemy", range: 10, effects: [{ block: "dmg.direct", type: "kinetic", amount: { flat: 30, compute: 1.5 } }] }]);
  const morphRes = commitBuild(s.ctx, s.world, A, { augments: { compute: 10, weapon: 0 }, programs: [morphed, baseBattery] });
  assert.equal(morphRes.ok, false, "enum-morphing a locked Program must fail");

  // Monotonic upgrade of `cn` (higher flat damage) IS allowed while locked.
  const upgraded = active("cn", [{ block: "del.target_enemy", range: 10, effects: [{ block: "dmg.direct", type: "tech", amount: { flat: 45, compute: 1.5 } }] }]);
  const upRes = commitBuild(s.ctx, s.world, A, { augments: { compute: 10, weapon: 0 }, programs: [upgraded, baseBattery] });
  assert.equal(upRes.ok, true, "pure monotonic upgrade of a locked Program must succeed");

  // Catalogue annotates sell-locked dependent Augment step as locked.
  const cat = buildCatalogue(s.ctx.pricing, s.world.players[A].build, DEFAULT_CATALOGUE, {
    sellLockSeconds: { cn: 45 },
    sellLockAugmentSeconds: { compute: 45 },
  });
  const compEntry = cat.stats.find((st) => st.id === "compute");
  assert.ok((compEntry?.down?.lockedSeconds ?? 0) > 0, "dependent Augment down step must be marked locked in catalogue");
});

// ---- Structural Rule 6: Full-build copy repricing, Illusion privacy, Disguise speed, Hash completeness ----

test("rule 6 (Copy): copy reprices on commit, illusions hide HP, disguise matches Drone speed, hashWorld covers all fields", () => {
  const s = duel();
  const a = operative(s, A);
  const b = operative(s, B);
  s.world.players[A].credits = 500_000;
  s.world.players[B].credits = 500_000;
  const spawnA = s.ctx.map.bases.find((base) => base.team === "A")!;
  const spawnB = s.ctx.map.bases.find((base) => base.team === "B")!;
  place(s, a, spawnA.x, spawnA.y);
  place(s, b, spawnB.x, spawnB.y);

  // copy reprices against copier's full build after Augment upgrade.
  const copier = active("cp", [{ block: "del.target_enemy", range: 10, affects: ["operative"], effects: [{ block: "frm.copy", budget: 200, seconds: 15 }] }]);
  const targetSpell = active("ts", [{ block: "del.target_enemy", range: 10, effects: [{ block: "dmg.direct", amount: { flat: 40, compute: 2 } }] }]);
  assert.equal(commitBuild(s.ctx, s.world, A, { augments: {}, programs: [copier] }).ok, true);
  assert.equal(commitBuild(s.ctx, s.world, B, { augments: {}, programs: [targetSpell] }).ok, true);
  recharge(s, A);
  recharge(s, B);
  place(s, a, 38, 20);
  place(s, b, 42, 20);
  cast(s, B, "ts", { target: a }, 1);
  run(s, 6);
  cast(s, A, "cp", { target: b }, 1);
  run(s, 6);
  const copyCostBefore = s.world.players[A].copy?.state.prog.cost.credits ?? 0;
  // Upgrade Compute in base after copying -> copy surcharge must increase immediately on commitBuild!
  place(s, a, spawnA.x, spawnA.y);
  assert.equal(commitBuild(s.ctx, s.world, A, { augments: { compute: 15 }, programs: [copier] }).ok, true);
  const copyCostAfter = s.world.players[A].copy?.state.prog.cost.credits ?? 0;
  assert.ok(copyCostAfter > copyCostBefore, `copy surcharge must reprice upward after buying Compute (${copyCostBefore} -> ${copyCostAfter})`);

  // decoy snapshots owner's injured HP rather than exposing healthy 100% HP.
  place(s, a, 38, 20);
  a.hp = Math.floor(a.maxHp * 0.5);
  const dec = active("dc", [{ block: "wld.decoy", distance: 4, seconds: 5, integrity: 200 }]);
  equip(s, A, [dec]);
  cast(s, A, "dc", { x: 40, y: 20 }, 1);
  run(s, 6);
  const viewB = buildPlayerView(s.ctx, s.world, B);
  const enemyOps = viewB.entities.filter((e) => e.kind === "operative" && e.team === "A");
  assert.equal(enemyOps.length, 2, "enemy sees both Operative and decoy as operatives");
  assert.ok(Math.abs(enemyOps[0].integrity - enemyOps[1].integrity) <= 20, `decoy HP must mirror injured owner (${enemyOps[0].integrity} vs ${enemyOps[1].integrity})`);

  // hashWorld() detects perturbations on all newly covered mutable fields.
  const h0 = hashWorld(s.world);
  a.campId = 7;
  assert.notEqual(hashWorld(s.world), h0, "entity.campId must affect hashWorld");
  a.campId = -1;
  a.aliveSince = 999;
  assert.notEqual(hashWorld(s.world), h0, "entity.aliveSince must affect hashWorld");
  a.aliveSince = 0;
  a.prefersStructures = true;
  assert.notEqual(hashWorld(s.world), h0, "entity.prefersStructures must affect hashWorld");
  a.prefersStructures = false;
  a.uptime.immunity = [1, 10];
  assert.notEqual(hashWorld(s.world), h0, "entity.uptime must affect hashWorld");
  delete a.uptime.immunity;
  s.world.players[A].rosterAlias[1] = 12345;
  assert.notEqual(hashWorld(s.world), h0, "player.rosterAlias must affect hashWorld");
});
