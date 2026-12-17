// Wave 6 Mobility tests: mob.grapple, mob.return, mob.swap, mob.terrain_pass, mob.carry_ally, mob.portal,
// plus cc.ground interaction and mob.dash.toward catalogue switch.
import assert from "node:assert/strict";
import { test } from "node:test";
import balance from "../../../../content/balance.json" with { type: "json" };
import pricing from "../../../../content/pricing.json" with { type: "json" };
import type { BalanceData, PricingData } from "../../src/index.ts";
import { createPreview, isNav } from "../../src/index.ts";
import { operative, place, run, scene, send } from "../helpers.ts";
import { active, cast, equip, errorsOf, total, A, B } from "../programs.ts";

test("mob.grapple resolver: hooks an enemy unit or wall and zips caster to the impact point", () => {
  const s = scene();
  const a = operative(s, A);
  const b = operative(s, B);
  equip(s, A, [active("hook", [{ block: "mob.grapple", range: 12, width: 0.8, speed: 36, pullSpeed: 36, terrain: true }])]);
  place(s, a, 38, 20);
  place(s, b, 46, 20);
  cast(s, A, "hook", { x: 48, y: 20 });
  run(s, 25);
  assert.ok(a.x > 43, `caster zipped to hooked enemy: a.x=${a.x.toFixed(2)}`);
  // Wall grapple: fire straight up toward the lane wall at y=14.
  place(s, a, 40, 20);
  s.world.players[A].programs[0].charges = 1;
  cast(s, A, "hook", { x: 40, y: 12 });
  run(s, 25);
  assert.ok(a.y < 17, `caster zipped to wall latch point: a.y=${a.y.toFixed(2)}`);
});

test("mob.grapple price: grows with range, pullSpeed and terrain latch", () => {
  const base = active("g0", [{ block: "mob.grapple", range: 5, width: 0.5, speed: 24, pullSpeed: 20, terrain: false }]);
  const longer = active("g1", [{ block: "mob.grapple", range: 15, width: 0.5, speed: 24, pullSpeed: 20, terrain: false }]);
  const fasterPull = active("g2", [{ block: "mob.grapple", range: 5, width: 0.5, speed: 24, pullSpeed: 40, terrain: false }]);
  const wallLatch = active("g3", [{ block: "mob.grapple", range: 5, width: 0.5, speed: 24, pullSpeed: 20, terrain: true }]);
  assert.ok(total([longer]) > total([base]), "longer range costs more");
  assert.ok(total([fasterPull]) > total([base]), "faster pullSpeed costs more");
  assert.ok(total([wallLatch]) > total([base]), "terrain latch costs more");
});

test("mob.return resolver: drops return anchor and snaps caster back on recast or auto-expiry", () => {
  // Auto-expiry case.
  const s = scene();
  const a = operative(s, A);
  equip(s, A, [active("ret", [{ block: "mob.return", seconds: 1.5, auto: true }])]);
  place(s, a, 38, 20);
  cast(s, A, "ret");
  run(s, 3);
  place(s, a, 48, 20);
  assert.ok(a.x > 47);
  run(s, 50);
  assert.ok(Math.abs(a.x - 38) < 1, `auto-return snapped caster back to anchor: x=${a.x.toFixed(2)}`);

  // Manual recast case (auto: false + act.recast): snaps back immediately on second cast.
  const s2 = scene();
  const a2 = operative(s2, A);
  equip(s2, A, [
    active("ret2", [{ block: "mob.return", seconds: 4, auto: false }], {
      recast: { block: "act.recast", window: 4, stages: [{ block: "act.stage", do: [{ block: "mob.return", seconds: 4, auto: false }] }] },
    }),
  ]);
  place(s2, a2, 38, 20);
  cast(s2, A, "ret2");
  run(s2, 3);
  place(s2, a2, 48, 20);
  cast(s2, A, "ret2");
  run(s2, 3);
  assert.ok(Math.abs(a2.x - 38) < 1, `manual recast snapped caster back immediately: x=${a2.x.toFixed(2)}`);
});

test("mob.return price: grows with window duration", () => {
  const short = active("r1", [{ block: "mob.return", seconds: 2, auto: true }]);
  const long = active("r2", [{ block: "mob.return", seconds: 8, auto: true }]);
  assert.ok(total([long]) > total([short]));
});

test("mob.swap resolver: exchanges caster and target positions and respects spell shield", () => {
  const s = scene();
  const a = operative(s, A);
  const b = operative(s, B);
  equip(s, A, [
    active("swp", [{ block: "del.target_enemy", range: 10, effects: [{ block: "mob.swap" }] }], {
      charges: { block: "act.charges", max: 2, sources: [{ block: "rch.time", seconds: 10 }] },
    }),
  ]);
  equip(s, B, [active("ward", [{ block: "def.spell_shield", charges: 1, seconds: 5 }])]);
  place(s, a, 38, 20);
  place(s, b, 45, 20);
  // First: spell shield blocks the swap completely.
  cast(s, B, "ward");
  run(s, 2);
  cast(s, A, "swp", { target: b });
  run(s, 3);
  assert.ok(Math.abs(a.x - 38) < 0.5 && Math.abs(b.x - 45) < 0.5, "spell shield blocked mob.swap");
  // Second: once spell shield is spent, positions swap cleanly.
  cast(s, A, "swp", { target: b });
  run(s, 3);
  assert.ok(Math.abs(a.x - 45) < 1 && Math.abs(b.x - 38) < 1, `positions swapped: a.x=${a.x.toFixed(1)}, b.x=${b.x.toFixed(1)}`);
});

test("mob.swap price: positive and scales with cast range", () => {
  const near = active("s1", [{ block: "del.target_enemy", range: 4, effects: [{ block: "mob.swap" }] }]);
  const far = active("s2", [{ block: "del.target_enemy", range: 12, effects: [{ block: "mob.swap" }] }]);
  assert.ok(total([far]) > total([near]) && total([near]) > total([]));
});

test("mob.terrain_pass resolver: allows walking straight through a wall and snaps cleanly on expiry", () => {
  const s = scene();
  const a = operative(s, A);
  equip(s, A, [active("ph", [{ block: "mob.terrain_pass", seconds: 2 }])]);
  // Wall sits between lane y=14 and alley y=8.5 at x=40.
  place(s, a, 40, 15);
  cast(s, A, "ph");
  run(s, 3);
  assert.equal(a.terrainPass, true, "terrainPass active");
  send(s, A, { type: "move", x: 40, y: 11 }); // directly inside the solid wall!
  run(s, 30);
  assert.ok(a.y < 13.5, `phased straight into/through wall: y=${a.y.toFixed(2)}`);
  // Let terrain_pass expire — movement snaps unit out onto legal nav ground.
  run(s, 45);
  assert.equal(a.terrainPass, false);
  assert.equal(isNav(s.ctx.grid, a.x, a.y, a.radius), true, `snapped back to legal nav cell at (${a.x.toFixed(2)}, ${a.y.toFixed(2)})`);
});

test("mob.terrain_pass price: grows with duration", () => {
  const short = active("p1", [{ block: "mob.terrain_pass", seconds: 1.5 }]);
  const long = active("p2", [{ block: "mob.terrain_pass", seconds: 6 }]);
  assert.ok(total([long]) > total([short]));
});

test("mob.carry_ally resolver: pulls an ally straight to the caster", () => {
  const s = scene();
  const a0 = operative(s, 0);
  const a1 = operative(s, 1);
  equip(s, 0, [active("pull", [{ block: "del.target_ally", range: 12, includeSelf: false, effects: [{ block: "mob.carry_ally", speed: 36 }] }])]);
  place(s, a0, 35, 20);
  place(s, a1, 45, 20);
  cast(s, 0, "pull", { target: a1 });
  run(s, 20);
  assert.ok(Math.abs(a1.x - 35) < 1.5, `ally pulled to rescuer: a1.x=${a1.x.toFixed(2)}`);
});

test("mob.carry_ally price: grows with pull speed and range", () => {
  const base = active("c0", [{ block: "del.target_ally", range: 6, includeSelf: false, effects: [{ block: "mob.carry_ally", speed: 15 }] }]);
  const faster = active("c1", [{ block: "del.target_ally", range: 6, includeSelf: false, effects: [{ block: "mob.carry_ally", speed: 50 }] }]);
  const farther = active("c2", [{ block: "del.target_ally", range: 14, includeSelf: false, effects: [{ block: "mob.carry_ally", speed: 15 }] }]);
  assert.ok(total([faster]) > total([base]), "faster speed costs more");
  assert.ok(total([farther]) > total([base]), "longer range costs more");
});

test("mob.carry_ally check: refused where its unit is the owner (del.self, or run by a trigger), kept below an ally delivery", () => {
  const pull = { block: "mob.carry_ally", speed: 30 };
  const owner = /pulls an ally to its owner, and here its unit is the owner/;
  assert.ok(errorsOf(active("s", [{ block: "del.self", effects: [pull] }])).some((e) => owner.test(e)), "inside del.self");
  const onHit = { id: "h", root: { block: "act.passive", trigger: { block: "trg.on_attack_hit", effects: [pull] } } };
  assert.ok(errorsOf(onHit).some((e) => owner.test(e)), "in an on-hit trigger");
  const delayed = { id: "d", root: { block: "act.passive", trigger: { block: "trg.on_attack_hit", effects: [{ block: "del.delay", seconds: 0.5, then: [pull] }] } } };
  assert.ok(errorsOf(delayed).some((e) => owner.test(e)), "behind a delay in an on-hit trigger");
  assert.deepEqual(errorsOf(active("a", [{ block: "del.target_ally", range: 8, includeSelf: false, effects: [pull] }])), []);
  assert.deepEqual(errorsOf(active("n", [{ block: "del.nova", radius: 4, side: "ally", effects: [pull] }])), []);
});

test("mob.portal resolver: teleports stepping allied Operatives across the portal pair with cooldown", () => {
  const s = scene();
  const a0 = operative(s, 0);
  const a1 = operative(s, 1);
  equip(s, 0, [active("gate", [{ block: "mob.portal", range: 12, radius: 1.5, seconds: 8, twoWay: true, bothTeams: false }])]);
  place(s, a0, 35, 20);
  place(s, a1, 35.5, 20);
  cast(s, 0, "gate", { x: 47, y: 20 });
  // The pads arm half a second after the cast.
  run(s, 20);
  assert.ok(Math.abs(a0.x - 47) < 1.5, `caster stepped through portal to exit: a0.x=${a0.x.toFixed(2)}`);
  assert.ok(Math.abs(a1.x - 47) < 1.5, `ally stepped through portal to exit: a1.x=${a1.x.toFixed(2)}`);
  // Cooldown prevents immediate bounce-back on the exit pad during the first 1.5 s.
  run(s, 30);
  assert.ok(Math.abs(a0.x - 47) < 1.5, "2 s portal cooldown prevents immediate bounce-back");
  // After 2 s cooldown expires, twoWay exit returns a0 back to entry at x=35.
  run(s, 40);
  assert.ok(Math.abs(a0.x - 35) < 1.5, `twoWay exit returned caster after cooldown: a0.x=${a0.x.toFixed(2)}`);

  // One-way portal (twoWay: false) does not send anyone back from the exit.
  const s2 = scene();
  const u0 = operative(s2, 0);
  equip(s2, 0, [active("gate1", [{ block: "mob.portal", range: 12, radius: 1.5, seconds: 8, twoWay: false, bothTeams: false }])]);
  place(s2, u0, 35, 20);
  cast(s2, 0, "gate1", { x: 47, y: 20 });
  run(s2, 20);
  assert.ok(Math.abs(u0.x - 47) < 1.5, "one-way portal sent caster to exit");
  run(s2, 75);
  assert.ok(Math.abs(u0.x - 47) < 1.5, "one-way exit does not teleport back");
});

test("mob.portal price: grows with range, lifetime, and twoWay; cheaper when enemies can also use it", () => {
  const base = active("p0", [{ block: "mob.portal", range: 10, radius: 1.2, seconds: 8, twoWay: false, bothTeams: false }]);
  const farther = active("p1", [{ block: "mob.portal", range: 18, radius: 1.2, seconds: 8, twoWay: false, bothTeams: false }]);
  const longer = active("p2", [{ block: "mob.portal", range: 10, radius: 1.2, seconds: 14, twoWay: false, bothTeams: false }]);
  const twoWay = active("p3", [{ block: "mob.portal", range: 10, radius: 1.2, seconds: 8, twoWay: true, bothTeams: false }]);
  const shared = active("p4", [{ block: "mob.portal", range: 10, radius: 1.2, seconds: 8, twoWay: false, bothTeams: true }]);
  assert.ok(total([farther]) > total([base]), "longer range costs more");
  assert.ok(total([longer]) > total([base]), "longer lifetime costs more");
  assert.ok(total([twoWay]) > total([base]), "twoWay costs more");
  assert.ok(total([base]) > total([shared]), "allowing enemies through lowers price");
});

test("catalogue offers mob.dash.toward mode switch (dash_to_unit reachable via +/-)", () => {
  const pv = createPreview(balance as BalanceData, pricing as PricingData, 6, 1);
  const stride = pv.catalogue({ augments: {}, programs: [] }).additions.find((s) => s.targetId === "stride");
  assert.ok(stride);
  const steps = pv.catalogue(stride.build).programs[0].steps;
  assert.ok(steps.some((s) => s.block === "mob.dash" && s.field === "toward" && s.id.endsWith(":set:target")));
});
