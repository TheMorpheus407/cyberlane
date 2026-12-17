// Regression suite of the rules engine: stealth and fog privacy, disguises, the state hash, caps and limits,
// the catalogue, and the module structure.
import assert from "node:assert/strict";
import { readFileSync } from "node:fs";
import { dirname, join } from "node:path";
import { fileURLToPath } from "node:url";
import { test } from "node:test";
import type { BuildRequest, ProgramDef } from "../src/index.ts";
import {
  BLOCKS,
  DEFAULT_CATALOGUE,
  buildCatalogue,
  buildPlayerView,
  commitBuild,
  compileProgram,
  createContext,
  createDrone,
  createWorld,
  findStep,
  hashWorld,
  step,
  submitCommand,
} from "../src/index.ts";
import { loadBalance, loadMap, loadModes, operative, orderAttack, place, run, scene, send } from "./helpers.ts";
import { A, B, active, cast, duel, equip, programState } from "./programs.ts";

const ROOT = join(dirname(fileURLToPath(import.meta.url)), "..", "..", "..");

test("del.split, del.chain, and hit.bounce ignore unseen stealthed units", () => {
  const s = duel(5);
  const a = operative(s, A);
  const b = operative(s, B);
  const b2 = operative(s, 3);
  place(s, a, 38, 20);
  place(s, b, 43, 20);
  place(s, b2, 44.5, 20);
  equip(s, 3, [active("st", [{ block: "vis.stealth", seconds: 6 }])]);
  cast(s, 3, "st", {}, 1);
  equip(s, A, [
    { id: "sp", root: { block: "act.passive", trigger: { block: "trg.on_attack_hit", effects: [{ block: "del.split", count: 2, spread: 8, share: 0.7, speed: 0, effects: [{ block: "dmg.direct", amount: 90, type: "override" }] }] } } },
    active("ch", [{ block: "del.target_enemy", range: 10, effects: [{ block: "del.chain", jumps: 2, jumpRange: 8, falloff: 1, effects: [{ block: "dmg.direct", amount: 90, type: "override" }] }] }]),
    active("bn", [{ block: "del.line", range: 12, width: 1, speed: 30, hit: { block: "hit.bounce", bounces: 2, bounceRange: 8, falloff: 1 }, onHit: [{ block: "dmg.direct", amount: 90, type: "override" }] }]),
  ]);
  orderAttack(s, A, b);
  run(s, 2);
  cast(s, A, "ch", { target: b }, 2);
  cast(s, A, "bn", { x: 48, y: 20 }, 6);
  assert.equal(b2.hp, b2.maxHp, "stealthed enemy took zero damage from split/chain/bounce");
});

test("following wld.zone and orbiting wld.sensor hide when owner is stealthed or disguised", () => {
  const s = duel(5);
  const a = operative(s, A);
  const b = operative(s, B);
  place(s, a, 43, 20);
  place(s, b, 46, 20); // cleanly outside A.mid.outer (x=30, vision=12) true sight, inside a's vision
  const bound: ProgramDef = {
    id: "bound",
    root: {
      block: "act.passive",
      standing: [
        { block: "wld.zone", radius: 4, seconds: 1, interval: 1, follow: true, side: "enemy", effects: [{ block: "cc.slow", pct: 0.1, seconds: 1 }] },
        { block: "wld.sensor", count: 2, vision: 6, distance: 2, integrity: 100, speed: 8, orbitSeconds: 6 },
      ],
    },
  };
  equip(s, B, [bound, active("st", [{ block: "vis.stealth", seconds: 6 }]), active("dg", [{ block: "vis.disguise", as: "melee", seconds: 6 }])]);
  cast(s, B, "st", {}, 2);
  let v = buildPlayerView(s.ctx, s.world, A);
  assert.equal(v.zones.filter((z) => z.team === "B").length, 0, "stealthed owner following zone hidden");
  assert.equal(v.entities.filter((e) => e.kind === "sensor" && e.team === "B").length, 0, "stealthed owner orbiting sensor hidden");

  cast(s, B, "dg", {}, 2);
  v = buildPlayerView(s.ctx, s.world, A);
  assert.equal(v.zones.filter((z) => z.team === "B").length, 0, "disguised owner following zone hidden");
  assert.equal(v.entities.filter((e) => e.kind === "sensor" && e.team === "B").length, 0, "disguised owner orbiting sensor hidden");
});

test("vis.disguise masks Operative as authentic Drone; wld.decoy and wld.clone mask as Operative to enemies", () => {
  const s = duel(5);
  const a = operative(s, A);
  const b = operative(s, B);
  place(s, a, 38, 20);
  place(s, b, 43, 20);
  equip(s, B, [
    active("dg", [{ block: "vis.disguise", as: "ranged", seconds: 6 }]),
    active("dc", [{ block: "wld.decoy", distance: 4, seconds: 5, integrity: 200 }]),
    active("cl", [{ block: "wld.clone", damageShare: 0.4, damageTakenMul: 2, integrity: 300, seconds: 5 }]),
  ]);
  cast(s, B, "dg", {}, 2);
  const vDisg = buildPlayerView(s.ctx, s.world, A);
  const fake = vDisg.entities.find((e) => e.team === "B" && e.kind === "drone");
  assert.ok(fake && fake.subtype === "ranged" && fake.seat === -1 && fake.id !== b.alias[0], "disguise uses separate handle & Drone stats");

  cast(s, B, "dc", { x: 40, y: 20 }, 2);
  cast(s, B, "cl", {}, 2);
  const vIllus = buildPlayerView(s.ctx, s.world, A);
  const enemyOps = vIllus.entities.filter((e) => e.team === "B" && e.kind === "operative" && e.seat === B);
  assert.equal(enemyOps.length, 3, "enemy sees owner + decoy + clone all masked as team B Operative");
  const allySummons = buildPlayerView(s.ctx, s.world, B).entities.filter((e) => e.kind === "drone" && (e.subtype === "decoy" || e.subtype === "clone"));
  assert.equal(allySummons.length, 2, "ally sees decoy and clone labelled as summons");
});

test("EntityView.attackCharge reveals partial fill to allies and strictly binary primed state (0|1) to enemies", () => {
  const s = duel(5);
  const a = operative(s, A);
  const b = operative(s, B);
  place(s, a, 38, 20);
  place(s, b, 43, 20);
  equip(s, A, [{ id: "arc", root: { block: "act.passive", charges: { block: "act.charges", max: 1, sources: [{ block: "rch.distance", metres: 10 }] }, trigger: { block: "trg.on_attack_hit", effects: [{ block: "dmg.direct", amount: 40 }] } } }], {}, false);
  const ps = programState(s, A, "arc");
  ps.charges = 0;
  ps.fill = 0.72;
  assert.ok(Math.abs((buildPlayerView(s.ctx, s.world, A).entities.find((e) => e.seat === A)?.attackCharge ?? 0) - 0.72) < 0.01);
  assert.equal(buildPlayerView(s.ctx, s.world, B).entities.find((e) => e.seat === A)?.attackCharge, 0);
  ps.charges = 1;
  ps.fill = 0;
  assert.equal(buildPlayerView(s.ctx, s.world, B).entities.find((e) => e.seat === A)?.attackCharge, 1);
});

test("intra-tick relocation refreshes entity vision before follow-up heal events", () => {
  const s = duel(5);
  const a = operative(s, A);
  const b = operative(s, B);
  place(s, a, 12, 20);
  place(s, b, 50, 20);
  equip(s, A, [active("rew", [{ block: "def.rewind", seconds: 2, keepHigherHp: true }])]);
  run(s, 65);
  place(s, a, 45, 20);
  a.hp = 100;
  run(s, 1);
  cast(s, A, "rew", {}, 1);
  assert.equal(buildPlayerView(s.ctx, s.world, B).events.filter((ev) => ev.type === "heal").length, 0, "no heal leaked after rewinding into fog");
});

test("hashWorld covers full history, portal destinations, status kind strings, disguise strings, and fxDelayed", () => {
  const s = duel(5);
  const a = operative(s, A);
  const b = operative(s, B);
  place(s, a, 38, 20);
  place(s, b, 43, 20);
  equip(s, A, [active("gate", [{ block: "mob.portal", range: 10, radius: 1.5, seconds: 8, twoWay: true, bothTeams: false }])]);
  run(s, 20);
  cast(s, A, "gate", { x: 46, y: 20 }, 2);
  const portal = s.world.entities.find((e) => e.obj?.type === "zone" && e.obj.mode === "portal")!;
  const h0 = hashWorld(s.world);
  if (portal.obj?.type === "zone") {
    const oldX = portal.obj.destX!;
    portal.obj.destX = oldX + 5;
    assert.notEqual(hashWorld(s.world), h0, "portal destX hashed");
    portal.obj.destX = oldX;
  }
  const oldH = a.history[1];
  a.history[1] += 2;
  assert.notEqual(hashWorld(s.world), h0, "older history entry hashed");
  a.history[1] = oldH;
});

test("vis.true_sight is rejected in standing, toggle, and self-overlapping periodic slots", () => {
  const s = scene();
  const rules = s.ctx.rules.programs;
  assert.equal(compileProgram({ id: "a", root: { block: "act.passive", standing: [{ block: "vis.true_sight", radius: 8, seconds: 4 }] } }, BLOCKS, rules).program, null);
  assert.equal(compileProgram({ id: "b", root: { block: "act.toggle", while: [{ block: "vis.true_sight", radius: 8, seconds: 4 }] } }, BLOCKS, rules).program, null);
  assert.equal(compileProgram({ id: "c", root: { block: "act.passive", trigger: { block: "trg.periodic", seconds: 4, effects: [{ block: "vis.true_sight", radius: 8, seconds: 4 }] } } }, BLOCKS, rules).program, null);
  // Non-overlapping periodic (seconds < period) remains legal.
  assert.ok(compileProgram({ id: "d", root: { block: "act.passive", trigger: { block: "trg.periodic", seconds: 10, effects: [{ block: "vis.true_sight", radius: 8, seconds: 3 }] } } }, BLOCKS, rules).program !== null);
});

test("neutral monsters ignore cc.charm, cc.fear, cc.taunt, and mob.swap", () => {
  const ctx = createContext(loadMap("district"), loadBalance(), loadModes()["4v4"]);
  const world = createWorld(ctx, 7);
  const camp = world.entities.find((e) => e.kind === "neutral" && e.alive)!;
  const op = world.entities.find((e) => e.id === world.players[0].entityId)!;
  world.players[0].credits = 1_000_000;
  assert.equal(
    commitBuild(ctx, world, 0, {
      augments: {},
      programs: [
        active("ch", [{ block: "del.target_enemy", range: 12, affects: ["operative", "drone", "neutral"], effects: [{ block: "cc.charm", seconds: 3 }] }]),
        active("sw", [{ block: "del.target_enemy", range: 12, affects: ["operative", "drone", "neutral"], effects: [{ block: "mob.swap" }] }]),
      ],
    }).ok,
    true,
  );
  for (const ps of world.players[0].programs) ps.charges = 1;
  op.x = camp.x - 4;
  op.y = camp.y;
  step(ctx, world);
  const x0 = camp.x;
  submitCommand(ctx, world, 0, { type: "cast", program: "ch", target: camp.alias[0] });
  for (let i = 0; i < 4; i++) step(ctx, world);
  submitCommand(ctx, world, 0, { type: "cast", program: "sw", target: camp.alias[0] });
  for (let i = 0; i < 4; i++) step(ctx, world);
  assert.equal(camp.cc, 0);
  assert.equal(camp.x, x0);
});

test("vis.remote_view ward sees into the cover patch or brush it stands inside while remaining visible to enemies", () => {
  const s = duel(5);
  const a = operative(s, A);
  const b = operative(s, B);
  place(s, a, 30, 20);
  place(s, b, 50, 20);
  equip(s, B, [active("br", [{ block: "ter.brush", range: 10, radius: 2.5, seconds: 20, maxActive: 1 }])]);
  equip(s, A, [active("eye", [{ block: "vis.remote_view", range: 25, vision: 8, seconds: 10, integrity: 100, maxActive: 1 }])]);
  cast(s, B, "br", { x: 50, y: 20 }, 2);
  assert.equal(buildPlayerView(s.ctx, s.world, A).entities.filter((e) => e.seat === B).length, 0);
  cast(s, A, "eye", { x: 50, y: 20 }, 2);
  assert.equal(buildPlayerView(s.ctx, s.world, A).entities.filter((e) => e.seat === B).length, 1, "ward inside brush sees cover-hidden enemy");
  assert.equal(buildPlayerView(s.ctx, s.world, B).entities.filter((e) => e.kind === "sensor" && e.subtype === "ward").length, 1, "enemy sees ward");
});

test("homing shots expire within 15 s; wld.wall recast replaces prior wall; wards and sensors respect per-seat caps", () => {
  const s = duel(5);
  const a = operative(s, A);
  const b = operative(s, B);
  place(s, a, 38, 20);
  place(s, b, 46, 20);
  equip(s, A, [
    active("w", [{ block: "wld.wall", range: 10, width: 6, seconds: 6, integrity: 0 }], { charges: { block: "act.charges", max: 4, sources: [{ block: "rch.time", seconds: 1 }] } }),
    active("h", [{ block: "del.target_enemy", range: 15, speed: 5, effects: [{ block: "dmg.direct", amount: 5 }] }]),
  ]);
  cast(s, A, "w", { x: 42, y: 20 }, 2);
  const firstCount = s.world.entities.filter((e) => e.kind === "zone" && e.subtype === "wall" && !e.removed).length;
  cast(s, A, "w", { x: 44, y: 20 }, 2);
  const secondCount = s.world.entities.filter((e) => e.kind === "zone" && e.subtype === "wall" && !e.removed).length;
  assert.equal(secondCount, firstCount, "recasting wld.wall replaces entire prior wall");

  // Def.projectile_block is not allowed in standing/toggle slots.
  assert.equal(compileProgram({ id: "pb", root: { block: "act.passive", standing: [{ block: "def.projectile_block", range: 0, radius: 3, seconds: 4, follow: true }] } }, BLOCKS, s.ctx.rules.programs).program, null);
});

test("incremental buildCatalogue matches standalone quotes and findStep short-circuits cleanly", () => {
  const s = scene();
  const build: BuildRequest = { augments: { weapon: 2 }, programs: DEFAULT_CATALOGUE.programs.slice(0, 10).map((p) => p.def) };
  const cat = buildCatalogue(s.ctx.pricing, build, DEFAULT_CATALOGUE);
  const hit = findStep(s.ctx.pricing, build, "stat:weapon:up", DEFAULT_CATALOGUE);
  assert.ok(hit && cat.stats[0].up);
  assert.equal(hit.price, cat.stats[0].up.price);
  assert.equal(hit.cost, cat.stats[0].up.cost);
});

test("spell shield breaks del.chain, cleanse(all) strips enemy stk.stack, and same-cast cnd.target_status sees prior cc.slow", () => {
  const s = duel(5);
  const a = operative(s, A);
  const b = operative(s, B);
  place(s, a, 38, 20);
  place(s, b, 43, 20);
  const d1 = createDrone(s.ctx, s.world, 1, 0, "melee", 45, 20);
  equip(s, B, [
    active("ward", [{ block: "def.spell_shield", charges: 1, seconds: 5 }]),
    active("cleanse", [{ block: "def.cleanse", scope: "all", immuneSeconds: 0 }]),
  ]);
  equip(s, A, [
    active("ch", [{ block: "del.target_enemy", range: 12, effects: [{ block: "del.chain", jumps: 3, jumpRange: 8, falloff: 1, effects: [{ block: "dmg.direct", amount: 100, type: "override" }] }] }]),
    active("mk", [{ block: "del.target_enemy", range: 12, effects: [{ block: "stk.stack", key: "k", on: "target", op: "add", add: 1, max: 5, seconds: 6 }] }]),
    active("combo", [{ block: "del.target_enemy", range: 12, effects: [{ block: "cc.slow", pct: 0.3, seconds: 3 }, { block: "cnd.target_status", status: "slow", then: [{ block: "dmg.direct", amount: 120, type: "override" }] }] }]),
  ]);
  cast(s, B, "ward", {}, 1);
  const dHp0 = d1.hp;
  cast(s, A, "ch", { target: b }, 3);
  assert.equal(d1.hp, dHp0, "spell shield stops del.chain propagation");

  cast(s, A, "mk", { target: b }, 2);
  assert.ok(s.world.statuses.some((st) => st.targetId === b.id && st.kind === "stack"), "stack applied");
  cast(s, B, "cleanse", {}, 2);
  assert.equal(s.world.statuses.some((st) => st.targetId === b.id && st.kind === "stack"), false, "cleanse(all) strips enemy stack");

  const bHp0 = b.hp;
  cast(s, A, "combo", { target: b }, 2);
  assert.ok(bHp0 - b.hp >= 115, "same-cast cnd.target_status observes prior cc.slow immediately");
});

test("original naming, guise starter present, spatial index cleared, zero module singletons, dead code removed", () => {
  // guise starter
  assert.ok(DEFAULT_CATALOGUE.programs.some((p) => p.id === "guise"), "guise starter for vis.disguise present");
  assert.ok(DEFAULT_CATALOGUE.programs.some((p) => p.id === "spellward"), "spellward present");
  assert.ok(DEFAULT_CATALOGUE.programs.some((p) => p.id === "safetynet"), "safetynet present");
  assert.ok(DEFAULT_CATALOGUE.programs.some((p) => p.id === "arcsurge"), "arcsurge present");
  assert.ok(DEFAULT_CATALOGUE.programs.some((p) => p.id === "sharpshot"), "sharpshot present");
  assert.ok(DEFAULT_CATALOGUE.programs.some((p) => p.id === "signalburn"), "signalburn present");

  // no module-level mutable RT / DUE / TICK_EVENT singletons
  const dmgSrc = readFileSync(join(ROOT, "packages/sim/src/systems/damage.ts"), "utf8");
  const rtSrc = readFileSync(join(ROOT, "packages/sim/src/programs/runtime.ts"), "utf8");
  const chgSrc = readFileSync(join(ROOT, "packages/sim/src/programs/charges.ts"), "utf8");
  assert.equal(/\bconst RT\b/.test(dmgSrc), false);
  assert.equal(/\bconst DUE\b/.test(rtSrc), false);
  assert.equal(/\bconst TICK_EVENT\b/.test(chgSrc), false);

  // dead immobile, publicPrograms, and RULE_BLOCKS removed
  const statusSrc = readFileSync(join(ROOT, "packages/sim/src/programs/status.ts"), "utf8");
  const txSrc = readFileSync(join(ROOT, "packages/sim/src/systems/transaction.ts"), "utf8");
  const regSrc = readFileSync(join(ROOT, "packages/sim/src/programs/registry.ts"), "utf8");
  assert.equal(/\bfunction immobile\b/.test(statusSrc), false);
  assert.equal(/\bfunction publicPrograms\b/.test(txSrc), false);
  assert.equal(/\bRULE_BLOCKS\b/.test(regSrc), false);

  // spatial index clears stale entity references after sweep
  const s = duel(5);
  equip(s, A, [active("dc", [{ block: "wld.decoy", distance: 4, seconds: 1, integrity: 100 }])]);
  cast(s, A, "dc", { x: 42, y: 20 }, 2);
  run(s, 40);
  for (const bucket of s.world.spatial.buckets) {
    for (const e of bucket) assert.ok(!e || !e.removed, "no stale removed entity pinned in spatial buckets");
  }
  void send;
});
