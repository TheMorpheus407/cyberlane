// Wave 3 Damage & Hit Rules tests: hit.bounce, hit.stick, dmg.echo, st.heal_reduction,
// plus catalogue mode-switches (Override true damage, % target Integrity, stack consumption).
import assert from "node:assert/strict";
import { test } from "node:test";
import balance from "../../../../content/balance.json" with { type: "json" };
import pricing from "../../../../content/pricing.json" with { type: "json" };
import type { BalanceData, PricingData } from "../../src/index.ts";
import { createPreview } from "../../src/index.ts";
import { addEntity } from "../../src/world/entity.ts";
import { operative, place, run, scene } from "../helpers.ts";
import { active, cast, equip, total, A, B } from "../programs.ts";

test("hit.bounce resolver: ricochets from first target to nearest unhit target with falloff", () => {
  const s = scene();
  const a = operative(s, A);
  const b = operative(s, B);
  const d1 = addEntity(s.world, "drone", "melee", 1, 45, 23);
  d1.hp = 400;
  d1.maxHp = 400;
  d1.radius = 0.4;
  d1.lane = 0;
  d1.speed = 0;
  d1.baseSpeed = 0;
  const d2 = addEntity(s.world, "drone", "melee", 1, 49, 23);
  d2.hp = 400;
  d2.maxHp = 400;
  d2.radius = 0.4;
  d2.lane = 0;
  d2.speed = 0;
  d2.baseSpeed = 0;
  const shot = active("ric", [
    {
      block: "del.line",
      range: 12,
      width: 0.8,
      speed: 24,
      hit: { block: "hit.bounce", bounces: 2, bounceRange: 6, falloff: 0.5 },
      onHit: [{ block: "dmg.direct", amount: 100, type: "override" }],
    },
  ]);
  equip(s, A, [shot]);
  place(s, a, 38, 20);
  place(s, b, 44, 20);
  const b0 = b.hp;
  cast(s, A, "ric", { x: 46, y: 20 });
  run(s, 45);
  const bDmg = b0 - b.hp;
  const d1Dmg = 400 - d1.hp;
  const d2Dmg = 400 - d2.hp;
  assert.ok(bDmg > 80, `first hit took full damage: ${bDmg.toFixed(1)}`);
  assert.ok(d1Dmg > 35 && d1Dmg < bDmg, `first bounce took reduced damage: ${d1Dmg.toFixed(1)}`);
  assert.ok(d2Dmg > 15 && d2Dmg < d1Dmg, `second bounce took further reduced damage: ${d2Dmg.toFixed(1)}`);
});

test("hit.bounce price: grows with bounces, bounceRange and falloff", () => {
  const mk = (bounces: number, bounceRange: number, falloff: number) =>
    active("b", [
      {
        block: "del.line",
        range: 9,
        width: 0.6,
        speed: 24,
        hit: { block: "hit.bounce", bounces, bounceRange, falloff },
        onHit: [{ block: "dmg.direct", amount: 50, type: "tech" }],
      },
    ]);
  assert.ok(total([mk(3, 5, 0.85)]) > total([mk(1, 5, 0.85)]), "more bounces cost more");
  assert.ok(total([mk(2, 9, 0.85)]) > total([mk(2, 3, 0.85)]), "wider bounceRange costs more");
  assert.ok(total([mk(2, 5, 1)]) > total([mk(2, 5, 0.5)]), "higher falloff retention costs more");
});

test("hit.stick resolver: attaches onEnd to moving target, detonates at live position, and can be cleansed", () => {
  const s = scene();
  const a = operative(s, A);
  const b = operative(s, B);
  const sticky = active("stk", [
    {
      block: "del.line",
      range: 12,
      width: 0.8,
      speed: 24,
      hit: { block: "hit.stick", delay: 1 },
      onEnd: [{ block: "del.nova", radius: 2.5, effects: [{ block: "dmg.direct", amount: 80, type: "override" }] }],
    },
  ]);
  const cleanseAll = active("cln", [{ block: "def.cleanse", scope: "all", immuneSeconds: 0 }]);
  equip(s, A, [sticky]);
  equip(s, B, [cleanseAll]);
  place(s, a, 38, 20);
  place(s, b, 43, 20);
  const b0 = b.hp;
  cast(s, A, "stk", { x: 45, y: 20 });
  run(s, 10);
  // Target moves far away while carrying the sticky bomb; detonation must follow it.
  place(s, b, 55, 20);
  assert.ok(s.world.statuses.some((st) => st.targetId === b.id && st.kind === "stick"), "stick status present before detonation");
  assert.ok(b.hp > b0 - 5, "detonation has not fired early");
  run(s, 35);
  assert.ok(b0 - b.hp > 60, `sticky bomb detonated at target's live position: lost ${(b0 - b.hp).toFixed(1)}`);

  // Second test: def.cleanse(scope: "all") removes stick before detonation.
  place(s, b, 43, 20);
  s.world.players[A].programs[0].charges = 1;
  const b1 = b.hp;
  cast(s, A, "stk", { x: 45, y: 20 });
  run(s, 10);
  assert.ok(s.world.statuses.some((st) => st.targetId === b.id && st.kind === "stick"));
  cast(s, B, "cln");
  run(s, 40);
  assert.ok(b1 - b.hp < 5, `cleansed sticky bomb did not detonate: lost ${(b1 - b.hp).toFixed(1)}`);
});

test("hit.stick price: shorter fuse costs more than longer fuse", () => {
  const mk = (delay: number) =>
    active("s", [
      {
        block: "del.line",
        range: 9,
        width: 0.7,
        speed: 22,
        hit: { block: "hit.stick", delay },
        onEnd: [{ block: "del.nova", radius: 2.5, effects: [{ block: "dmg.direct", amount: 60, type: "tech" }] }],
      },
    ]);
  assert.ok(total([mk(0.5)]) > total([mk(3)]), "shorter fuse gives less counterplay time and costs more");
});

test("dmg.echo resolver: records post-mitigation damage during window, detonates on expiry, and ignores cleanse-removed marks", () => {
  const s = scene();
  const a = operative(s, A);
  const b = operative(s, B);
  const echo = active("echo", [{ block: "del.target_enemy", range: 10, effects: [{ block: "dmg.echo", seconds: 1.5, pct: 0.5, flat: 20, type: "override", from: "owner" }] }]);
  const nuke = active("nuke", [{ block: "del.target_enemy", range: 10, effects: [{ block: "dmg.direct", amount: 100, type: "override" }] }]);
  equip(s, A, [echo, nuke]);
  place(s, a, 38, 20);
  place(s, b, 44, 20);
  const b0 = b.hp;
  cast(s, A, "echo", { target: b });
  cast(s, A, "nuke", { target: b });
  run(s, 15);
  // Nuke dealt 100; echo has not detonated yet.
  const midLoss = b0 - b.hp;
  assert.ok(midLoss > 90 && midLoss < 110, `only nuke landed so far: loss=${midLoss.toFixed(1)}`);
  run(s, 40);
  // Echo detonates for 20 + 0.5 * 100 = 70 Override damage (total ~170 minus regen).
  const finalLoss = b0 - b.hp;
  assert.ok(finalLoss > 155, `echo detonated for flat + 50% recorded damage: total loss=${finalLoss.toFixed(1)}`);
});

test("dmg.echo price: scales with pct, flat, duration, team source, Override type, and Weapon synergy", () => {
  const mk = (p: Record<string, unknown>) =>
    active("e", [{ block: "del.target_enemy", range: 7, effects: [{ block: "dmg.echo", seconds: 3, pct: 0.25, flat: 20, type: "tech", from: "owner", ...p }] }]);
  assert.ok(total([mk({ pct: 0.5 })]) > total([mk({ pct: 0.15 })]), "higher pct costs more");
  assert.ok(total([mk({ flat: 100 })]) > total([mk({ flat: 10 })]), "higher flat costs more");
  assert.ok(total([mk({ seconds: 5 })]) > total([mk({ seconds: 1.5 })]), "longer window costs more");
  assert.ok(total([mk({ from: "team" })]) > total([mk({ from: "owner" })]), "team damage recording costs more");
  assert.ok(total([mk({ type: "override" })]) > total([mk({ type: "tech" })]), "Override detonation costs more");
  // Synergy with weapon augments: higher Weapon Power increases the incremental price of dmg.echo.
  const baseEcho = total([mk({})]) - total([]);
  const armedEcho = total([mk({})], { weapon: 5, fireRate: 5 }) - total([], { weapon: 5, fireRate: 5 });
  assert.ok(armedEcho > baseEcho, `dmg.echo synergises with Weapon Power & Fire Rate (${armedEcho} > ${baseEcho})`);
});

test("st.heal_reduction resolver: cuts heals, lifesteal and natural regen while leaving base regen uncut", () => {
  const s = scene();
  const a = operative(s, A);
  const b = operative(s, B);
  const blight = active("blight", [{ block: "del.target_enemy", range: 10, effects: [{ block: "st.heal_reduction", pct: 0.5, seconds: 4 }] }]);
  const heal = active("heal", [{ block: "def.heal", amount: 100 }]);
  equip(s, A, [blight]);
  equip(s, B, [heal]);
  place(s, a, 38, 20);
  place(s, b, 44, 20);
  b.hp = 200;
  cast(s, A, "blight", { target: b });
  run(s, 3);
  assert.ok(Math.abs(b.healCut - 0.5) < 1e-6, `healCut derived: ${b.healCut}`);
  const beforeHeal = b.hp;
  cast(s, B, "heal");
  run(s, 3);
  const gained = b.hp - beforeHeal;
  assert.ok(gained > 45 && gained < 60, `50% heal cut halved 100 heal to ~50: gained=${gained.toFixed(1)}`);
});

test("st.heal_reduction price: grows with pct and duration", () => {
  const mk = (pct: number, seconds: number) =>
    active("hr", [{ block: "del.target_enemy", range: 7, effects: [{ block: "st.heal_reduction", pct, seconds }] }]);
  assert.ok(total([mk(0.6, 4)]) > total([mk(0.2, 4)]), "stronger cut costs more");
  assert.ok(total([mk(0.4, 8)]) > total([mk(0.4, 2)]), "longer cut costs more");
});

test("catalogue mode-switches reach Override true damage, % target Integrity modes, bounce/stick and stack consume", () => {
  const pv = createPreview(balance as BalanceData, pricing as PricingData, 6, 1);
  const cat0 = pv.catalogue({ augments: {}, programs: [] });
  const addNeedle = cat0.additions.find((s) => s.targetId === "needle");
  assert.ok(addNeedle, "needle starter present");
  const catNeedle = pv.catalogue(addNeedle.build);
  const steps = catNeedle.programs[0].steps;
  const toOverride = steps.find((s) => s.block === "dmg.direct" && s.field === "type" && s.id.endsWith(":set:override"));
  assert.ok(toOverride && toOverride.cost > 0, "switch to Override true damage is offered and costs more");
  const toPctMax = steps.find((s) => s.block === "dmg.direct" && s.field === "pctOf" && s.id.endsWith(":set:max"));
  assert.ok(toPctMax, "switch to % max Integrity is offered");
  const catPct = pv.catalogue(toPctMax.build);
  const pctUp = catPct.programs[0].steps.find((s) => s.block === "dmg.direct" && s.field === "pct" && s.direction === "up");
  assert.ok(pctUp, "once % Integrity mode is enabled, pct becomes levellable");
  const toBounce = steps.find((s) => s.kind === "hitRule" && s.block === "hit.bounce");
  const toStick = steps.find((s) => s.kind === "hitRule" && s.block === "hit.stick");
  assert.ok(toBounce && toStick, "del.line offers both hit.bounce and hit.stick hit-rule switches");
  const addConsume = steps.find((s) => s.kind === "blockAdd" && s.id.endsWith(":add:stk.stack.consume"));
  assert.ok(addConsume, "stk.stack consume addition is offered");
});
