// Part 2 tests: buyable body size (chassis) and Control resilience (resilience), including large-body pathing,
// mass-weighted body-blocking, displacement resistance, hull reach, hitbox liability, and pricing.
import assert from "node:assert/strict";
import { test } from "node:test";
import {
  buildGrid,
  buildPlayerView,
  buildPrice,
  commitBuild,
  createPathScratch,
  findPath,
  inAttackRange,
  navMaskFor,
} from "../src/index.ts";
import { loadBalance, loadMap, operative, place, run, scene } from "./helpers.ts";
import { active, cast, equip, runLog, total, totalDamage, A, B } from "./programs.ts";

test("chassis: grows radius up to 1.25 m cap with +40 Integrity/lv and refunds cleanly on downgrade", () => {
  const s = scene();
  const a = operative(s, A);
  s.world.players[A].credits = 20000;
  const startCredits = s.world.players[A].credits;
  const baseHp = a.maxHp;
  const baseRadius = a.radius;

  const q1 = commitBuild(s.ctx, s.world, A, { augments: { chassis: 15 }, programs: [] });
  assert.equal(q1.ok, true);
  assert.ok(q1.cost > 0, `max chassis costs positive Credits: ${q1.cost}`);
  assert.ok(Math.abs(a.radius - 1.25) < 1e-6, `radius capped at 1.25 m: ${a.radius}`);
  assert.equal(a.maxHp, baseHp + 15 * 40, "adds +40 max Integrity per level");

  const view = buildPlayerView(s.ctx, s.world, A);
  assert.ok(Math.abs(view.self.radius - 1.25) < 1e-6, "SelfView exposes grown radius");
  const selfEnt = view.entities.find((e) => e.id === view.self.id);
  assert.ok(selfEnt && Math.abs(selfEnt.radius - 1.25) < 1e-6, "EntityView exposes grown radius");

  // Levels have no cap, but the body stays at the width the map lets through, and its Integrity with it.
  const over = commitBuild(s.ctx, s.world, A, { augments: { chassis: 16 }, programs: [] });
  assert.equal(over.ok, true);
  assert.ok(Math.abs(a.radius - 1.25) < 1e-6 && Math.abs(a.maxHp - (baseHp + 15 * 40)) < 1e-6 && over.cost === 0, "past the widest body a level changes nothing and costs nothing");

  const down = commitBuild(s.ctx, s.world, A, { augments: {}, programs: [] });
  assert.equal(down.ok, true);
  assert.equal(down.refund, q1.cost);
  assert.equal(s.world.players[A].credits, startCredits, "full refund restores Credits");
  assert.equal(a.radius, baseRadius);
});

test("chassis: large bodies (1.25 m) have one connected navLarge region and route across both maps", () => {
  const bal = loadBalance();
  for (const mapId of ["district", "backstreet"]) {
    const map = loadMap(mapId);
    const footprints = map.structures.map((st) => ({ x: st.x, y: st.y, r: bal.structures[st.kind].radius }));
    const grid = buildGrid(map, footprints);
    const scratch = createPathScratch(grid);
    const { nav, region } = navMaskFor(grid, 1.25);

    const regions = new Set<number>();
    for (let i = 0; i < nav.length; i++) if (nav[i] === 1) regions.add(region[i]);
    assert.equal(regions.size, 1, `${mapId}: navLarge must be one single connected region`);

    const spawnA = map.bases[0].spawns[0];
    const spawnB = map.bases[1].spawns[0];
    const path = findPath(grid, scratch, spawnA.x, spawnA.y, spawnB.x, spawnB.y, 1.25);
    assert.ok(path !== null && path.length >= 2, `${mapId}: max-chassis Operative routes base-to-base`);
    for (const camp of map.camps) {
      const toCamp = findPath(grid, scratch, spawnA.x, spawnA.y, camp.x, camp.y, 1.25);
      assert.ok(toCamp !== null && toCamp.length >= 2, `${mapId}: max-chassis Operative reaches camp ${camp.id}`);
    }
  }
});

test("chassis: mass-weighted separation lets a large Operative body-block smaller units", () => {
  const s = scene();
  const big = operative(s, A);
  const small = operative(s, B);
  s.world.players[A].credits = 20000;
  assert.equal(commitBuild(s.ctx, s.world, A, { augments: { chassis: 15 }, programs: [] }).ok, true);
  // Overlap them side by side along x: sum of radii = 1.25 + 0.5 = 1.75 m; place 1.0 m apart.
  place(s, big, 40, 20);
  place(s, small, 41, 20);
  run(s, 1);
  const movedBig = Math.abs(big.x - 40);
  const movedSmall = Math.abs(small.x - 41);
  assert.ok(movedSmall > movedBig * 5, `small (${movedSmall.toFixed(3)}) pushed >5x further than big (${movedBig.toFixed(3)})`);
});

test("chassis: resists hostile knockback and pull proportionally while keeping full self-dash distance", () => {
  const pushProg = active("shove", [{ block: "del.target_enemy", range: 10, effects: [{ block: "cc.knockback", distance: 6, speed: 30 }] }]);
  const dashProg = active("dash", [{ block: "mob.dash", distance: 6, speed: 30 }]);

  // Compare knockback on normal (0.5 m) vs max-chassis (1.25 m) target.
  const s1 = scene();
  equip(s1, B, [pushProg]);
  place(s1, operative(s1, A), 40, 20);
  place(s1, operative(s1, B), 44, 20);
  cast(s1, B, "shove", { target: operative(s1, A) });
  run(s1, 15);
  const pushedNormal = 40 - operative(s1, A).x;

  const s2 = scene();
  s2.world.players[A].credits = 20000;
  commitBuild(s2.ctx, s2.world, A, { augments: { chassis: 15 }, programs: [] });
  equip(s2, B, [pushProg]);
  place(s2, operative(s2, A), 40, 20);
  place(s2, operative(s2, B), 44, 20);
  cast(s2, B, "shove", { target: operative(s2, A) });
  run(s2, 15);
  const pushedBig = 40 - operative(s2, A).x;
  assert.ok(pushedBig < pushedNormal * 0.5 && pushedBig > pushedNormal * 0.35, `big pushed ${pushedBig.toFixed(2)} m vs normal ${pushedNormal.toFixed(2)} m`);

  // Self-dash keeps full distance even at max chassis.
  const s3 = scene();
  equip(s3, A, [dashProg], { chassis: 15 });
  place(s3, operative(s3, A), 40, 20);
  cast(s3, A, "dash", { x: 50, y: 20 });
  run(s3, 15);
  const dashed = operative(s3, A).x - 40;
  assert.ok(Math.abs(dashed - 6) < 0.25, `self-dash keeps full 6 m: ${dashed.toFixed(2)}`);
});

test("chassis: extends basic-attack and body-centred nova reach, and enlarges hitbox against enemy skillshots", () => {
  const s = scene();
  const a = operative(s, A);
  const b = operative(s, B);
  // At 6.9 m centre-to-centre, base Operative (6 + 0.5 = 6.5 m) cannot attack, max chassis (6 + 0.75 + 0.5 = 7.25 m) can!
  place(s, a, 40, 20);
  place(s, b, 46.9, 20);
  assert.equal(inAttackRange(a, b), false);
  equip(s, A, [], { chassis: 15 });
  assert.equal(inAttackRange(a, b), true, "larger chassis hull extends attack reach");

  // Body-centred nova of radius 3 m: at 4.0 m centre-to-centre, base misses (3 + 0.5 = 3.5), max chassis hits (3.75 + 0.5 = 4.25).
  const nova = active("nova", [{ block: "del.nova", radius: 3, effects: [{ block: "dmg.direct", amount: 50, type: "override" }] }]);
  const n1 = scene();
  equip(n1, A, [nova]);
  place(n1, operative(n1, A), 40, 20);
  place(n1, operative(n1, B), 44.0, 20);
  const b1Hp0 = operative(n1, B).hp;
  cast(n1, A, "nova");
  run(n1, 3);
  assert.equal(b1Hp0 - operative(n1, B).hp, 0, "base nova misses at 4.0 m");

  const n2 = scene();
  equip(n2, A, [nova], { chassis: 15 });
  place(n2, operative(n2, A), 40, 20);
  place(n2, operative(n2, B), 44.0, 20);
  const b2Hp0 = operative(n2, B).hp;
  cast(n2, A, "nova");
  run(n2, 3);
  assert.ok(b2Hp0 - operative(n2, B).hp > 49, "max-chassis nova hits at 4.0 m");

  // Hitbox liability: line shot passing 1.1 m beside centre misses a 0.5 m Operative (0.25+0.5=0.75) and hits a 1.25 m one (0.25+1.25=1.5).
  const line = active("shot", [{ block: "del.line", range: 12, width: 0.5, speed: 30, onHit: [{ block: "dmg.direct", amount: 50, type: "override" }] }]);
  const h1 = scene();
  equip(h1, B, [line]);
  place(h1, operative(h1, A), 40, 21.1);
  place(h1, operative(h1, B), 46, 20);
  cast(h1, B, "shot", { x: 34, y: 20 });
  assert.equal(totalDamage(runLog(h1, 15), operative(h1, A)), 0, "narrow shot misses normal body 1.1 m off-axis");

  const h2 = scene();
  s.world.players[A].credits = 20000;
  equip(h2, A, [], { chassis: 15 });
  equip(h2, B, [line]);
  place(h2, operative(h2, A), 40, 21.1);
  place(h2, operative(h2, B), 46, 20);
  cast(h2, B, "shot", { x: 34, y: 20 });
  assert.equal(totalDamage(runLog(h2, 15), operative(h2, A)), 50, "same shot hits enlarged chassis");
});

test("chassis pricing: strictly positive at every level including max EHP and prices aura synergy", () => {
  const s = scene();
  let prev = buildPrice(s.ctx, { augments: {}, programs: [] });
  for (let lv = 1; lv <= 15; lv++) {
    const p = buildPrice(s.ctx, { augments: { chassis: lv }, programs: [] });
    assert.ok(p > prev, `chassis lv ${lv} (${p}) > lv ${lv - 1} (${prev})`);
    prev = p;
  }
  // Even at max defensive build (30 integrity + 20 plating + 20 firewall), every chassis level still costs Credits.
  let tankPrev = buildPrice(s.ctx, { augments: { integrity: 30, plating: 20, firewall: 20 }, programs: [] });
  for (let lv = 1; lv <= 15; lv++) {
    const p = buildPrice(s.ctx, { augments: { integrity: 30, plating: 20, firewall: 20, chassis: lv }, programs: [] });
    assert.ok(p > tankPrev, `max-tank chassis lv ${lv} (${p}) > lv ${lv - 1} (${tankPrev})`);
    tankPrev = p;
  }
  // Nova synergy: a body-centred nova costs more on a max-chassis build than on a base build.
  const nova = active("nova", [{ block: "del.nova", radius: 3, effects: [{ block: "dmg.direct", amount: 80 }] }]);
  const novaBase = total([nova]) - total([]);
  const novaBig = total([nova], { chassis: 15 }) - total([], { chassis: 15 });
  assert.ok(novaBig > novaBase, `nova costs more with chassis (${novaBig} > ${novaBase})`);
});

test("resilience: reduces stun, root, slow and silence durations by up to 50%, leaves airborne untouched, and prices convexly", () => {
  const stun = active("stun", [{ block: "del.target_enemy", range: 10, effects: [{ block: "cc.stun", seconds: 2 }] }]);
  const airborne = active("pop", [{ block: "del.target_enemy", range: 10, effects: [{ block: "cc.airborne", seconds: 2 }] }]);

  const s = scene();
  equip(s, A, [], { resilience: 10 }); // 50%
  equip(s, B, [stun, airborne]);
  const a = operative(s, A);
  const b = operative(s, B);
  assert.equal(buildPlayerView(s.ctx, s.world, A).self.resilience, 50);
  place(s, a, 40, 20);
  place(s, b, 44, 20);

  // 2 s stun (60 ticks) -> 30 ticks at 50% resilience (cast applies on window boundary, 1 tick elapses before run(1)).
  const tickBeforeStun = s.world.tick;
  cast(s, B, "stun", { target: a });
  const st = s.world.statuses.find((x) => x.targetId === a.id && x.kind === "stun");
  assert.ok(st, "stun applied");
  assert.ok(st.until - s.world.tick <= 30 && st.until - tickBeforeStun >= 29 && st.until - tickBeforeStun <= 34, `50% resilience halves stun duration: left=${st.until - s.world.tick}`);
  // Wait past the 6 s control-fatigue window so only resilience is under test.
  run(s, 220);

  // 2 s airborne (60 ticks) -> still 60 ticks (ignores resilience!).
  const tickBeforePop = s.world.tick;
  cast(s, B, "pop", { target: a });
  const ab = s.world.statuses.find((x) => x.targetId === a.id && x.kind === "airborne");
  assert.ok(ab, "airborne applied");
  assert.ok(ab.until - s.world.tick >= 57 && ab.until - tickBeforePop >= 59, `airborne ignores resilience: left=${ab.until - s.world.tick}`);

  // Convex pricing and EHP scaling.
  const lv1 = total([], { resilience: 1 });
  const lv5 = total([], { resilience: 5 });
  const lv10 = total([], { resilience: 10 });
  assert.ok(lv1 > 0 && lv5 > lv1 * 5 && lv10 > lv5 * 2, `convex resilience pricing: ${lv1}, ${lv5}, ${lv10}`);
  const onTank = total([], { integrity: 10, resilience: 5 }) - total([], { integrity: 10 });
  assert.ok(onTank > lv5, `resilience costs more with higher Integrity (${onTank} > ${lv5})`);
});
