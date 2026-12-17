// The wave rules of content/balance.json (waveRules): programDroneDamageFactor, areaDroneHits, structureSplashRadius
// with structureSplashShare, reinforceFrontShare with reinforceDrones, droneStructureDamageFactor, and
// loneStructureCooldownFactor with guardRange. Every switch is staged once on and once off. Every scene starts from
// a balance with all wave rules off, whatever balance.json ships, and switches on only what the test names. The
// shipped values and determinism with the switches on are checked at the end.
import assert from "node:assert/strict";
import { test } from "node:test";
import { compileRules, createContext, createDrone, createWorld, getEntity, hashWorld, mergeBalance, step } from "../src/index.ts";
import type { BalanceData, DroneType, Entity, MapData, ModeData, SimEvent } from "../src/index.ts";
import { WAVE_RULES_OFF } from "../src/content/rules.ts";
import { reinforced, routeProgress } from "../src/systems/drones.ts";
import { hit, loadBalance, loadModes, operative, orderAttack, place, run, scene, structure, tinyMap } from "./helpers.ts";
import type { Scene } from "./helpers.ts";
import { A, B, HIT_50, active, cast, damageTo, equip, runLog } from "./programs.ts";
import type { CastOptions } from "./programs.ts";

const near = (a: number, b: number, eps = 1e-9): boolean => Math.abs(a - b) <= eps;

/**
 * balance.json with every wave rule off, whatever the file ships. reinforceDrones lists every Drone type at 0: a
 * patch can then set any of them, and with no count above 0 it compiles like WAVE_RULES_OFF.
 */
function balanceOff(): BalanceData {
  // Without the standing guard too (operative.guard), as `scene` in helpers.ts stages it.
  const shipped = loadBalance();
  const balance = shipped.operative.guard !== undefined ? mergeBalance(shipped, { operative: { guard: { leash: 0 } } }) : shipped;
  return { ...balance, waveRules: { ...WAVE_RULES_OFF, reinforceDrones: { melee: 0, ranged: 0, siege: 0 } } };
}

interface StageOptions {
  /** Drone waves come on their schedule; otherwise the first wave is pushed out of reach. */
  waves?: boolean;
  /** Towers and Cores shoot; otherwise their damage is 0. */
  armedStructures?: boolean;
  seed?: number;
}

/** A scene of the test map from a complete balance, staged like `scene` in helpers.ts. */
function sceneFrom(balance: BalanceData, options: StageOptions = {}): Scene {
  const staged = options.waves ? balance : mergeBalance(balance, { drones: { firstWaveSeconds: 1000000 } });
  const map: MapData = tinyMap();
  const mode: ModeData = { maps: [map.id], teamSize: 2, windowTicks: 3, automation: "scripted" };
  const ctx = createContext(map, staged, mode);
  const world = createWorld(ctx, options.seed ?? 1);
  if (!options.armedStructures) for (const s of world.structures) s.atkDamage = 0;
  return { ctx, world };
}

/** A scene with every wave rule off except the given ones, which are patched on top (unknown names throw). */
function withRules(waveRules: Record<string, unknown>, options: StageOptions = {}): Scene {
  return sceneFrom(mergeBalance(balanceOff(), { waveRules }), options);
}

/** A Drone that stands still and does not attack: a target, not an actor. */
function pinned(s: Scene, team: 0 | 1, x: number, y: number, type: DroneType = "melee"): Entity {
  const d = createDrone(s.ctx, s.world, team, 0, type, x, y);
  d.baseSpeed = 0;
  d.speed = 0;
  d.atkDamage = 0;
  d.baseAtkDamage = 0;
  place(s, d, x, y);
  return d;
}

/** A Drone that stands still but attacks whatever it picks as its target. */
function turret(s: Scene, team: 0 | 1, x: number, y: number, type: DroneType = "melee"): Entity {
  const d = createDrone(s.ctx, s.world, team, 0, type, x, y);
  d.baseSpeed = 0;
  d.speed = 0;
  place(s, d, x, y);
  return d;
}

/** The first member of the test map's camp, alive, pinned and harmless, at the given place. */
function neutral(s: Scene, x: number, y: number): Entity {
  const camp = s.world.camps[0];
  // No scheduled spawn may put it back at its post during the test.
  camp.respawnTick = -1;
  const e = getEntity(s.world, camp.members[0]) as Entity;
  e.alive = true;
  e.hp = e.maxHp;
  e.baseSpeed = 0;
  e.speed = 0;
  e.atkDamage = 0;
  e.baseAtkDamage = 0;
  place(s, e, x, y);
  return e;
}

/** Amounts of every damage event on a unit, in order. */
function amounts(log: SimEvent[], target: Entity): number[] {
  return damageTo(log, target).map((d) => d.amount);
}

/** Amounts of the damage events on a unit that came from one attacker. */
function amountsFrom(log: SimEvent[], target: Entity, attacker: Entity): number[] {
  return damageTo(log, target)
    .filter((d) => d.instance.attackerId === attacker.id)
    .map((d) => d.amount);
}

const ALL_CLASSES = ["operative", "drone", "neutral", "structure"];

/** A nova of 5 m around the owner that reaches every unit class. */
const NOVA_ALL = active("nova", [{ block: "del.nova", radius: 5, affects: ALL_CLASSES, effects: [HIT_50] }]);

/**
 * Seat 0 at (45, 18) next to team B's outer Node, with team B's Operative, a neutral and up to four enemy Drones
 * around it. All of them, the Node included, lie inside NOVA_ALL.
 */
function mixedCrowd(s: Scene, count: number): { drones: Entity[]; op: Entity; stray: Entity; tower: Entity } {
  place(s, operative(s, A), 45, 18);
  const op = operative(s, B);
  place(s, op, 47, 16.5);
  const stray = neutral(s, 45, 15.6);
  const spots: [number, number][] = [
    [43, 17.4],
    [43, 18.6],
    [41.5, 17.4],
    [41.5, 18.6],
  ];
  const drones = spots.slice(0, count).map(([x, y]) => pinned(s, 1, x, y));
  return { drones, op, stray, tower: structure(s, "B.mid.outer") };
}

/**
 * Seat 0 at (36, 17) aiming along +x, team B's Operative at (41.5, 17) and up to four enemy Drones between them,
 * 1.2 m to 1.5 m apart. A circle of 3 m at (40, 17), a cone of 7 m and 90 degrees, a line area of 7 m by 2 m and
 * a nova of 6 m all reach every one of them.
 */
function laneCrowd(s: Scene, count: number): { drones: Entity[]; op: Entity } {
  place(s, operative(s, A), 36, 17);
  const op = operative(s, B);
  place(s, op, 41.5, 17);
  const spots: [number, number][] = [
    [38.5, 16.4],
    [38.5, 17.6],
    [40, 16.4],
    [40, 17.6],
  ];
  return { drones: spots.slice(0, count).map(([x, y]) => pinned(s, 1, x, y)), op };
}

/** Length of a route given as a flat list of x, y pairs. */
function routeLength(route: number[]): number {
  let total = 0;
  for (let i = 2; i < route.length; i += 2) total += Math.hypot(route[i] - route[i - 2], route[i + 1] - route[i - 1]);
  return total;
}

/** The point of a route at the given arc length from its start. */
function pointAt(route: number[], arc: number): [number, number] {
  let left = arc;
  for (let i = 2; i < route.length; i += 2) {
    const len = Math.hypot(route[i] - route[i - 2], route[i + 1] - route[i - 1]);
    if (left <= len) {
      const t = len > 0 ? left / len : 0;
      return [route[i - 2] + (route[i] - route[i - 2]) * t, route[i - 1] + (route[i + 1] - route[i - 1]) * t];
    }
    left -= len;
  }
  return [route[route.length - 2], route[route.length - 1]];
}

/** Sorted Drone types of the Drones with an id of at least `fromId`, per team. */
function newDrones(s: Scene, fromId: number): [string[], string[]] {
  const fresh = s.world.entities.filter((e) => e.kind === "drone" && e.id >= fromId);
  return [0, 1].map((t) => fresh.filter((e) => e.team === t).map((e) => e.subtype).sort()) as [string[], string[]];
}

const WAVE = ["melee", "melee", "melee", "ranged", "ranged", "ranged"];

// Rule 1: programDroneDamageFactor.

test("programDroneDamageFactor: Program damage on Drones is scaled; Operatives, neutrals and structures are not", () => {
  for (const factor of [0.5, 1]) {
    const s = withRules({ programDroneDamageFactor: factor });
    const { drones, op, stray, tower } = mixedCrowd(s, 1);
    const d = drones[0];
    equip(s, A, [NOVA_ALL, active("zap", [{ block: "del.target_enemy", range: 10, effects: [HIT_50] }])]);
    const log = cast(s, A, "nova").log;
    assert.deepEqual(amounts(log, d), [50 * factor], `area hit on the Drone, factor ${factor}`);
    assert.deepEqual(amounts(log, op), [50], "the Operative takes the full amount");
    assert.deepEqual(amounts(log, stray), [50], "the neutral takes the full amount");
    assert.deepEqual(amounts(log, tower), [25], "the structure keeps structureDamageFactor 0.5 and nothing else");
    assert.deepEqual(amounts(cast(s, A, "zap", { target: d }).log, d), [50 * factor], "a targeted hit is scaled the same way");
    // A basic attack is no Program damage.
    orderAttack(s, A, d);
    const basics = damageTo(runLog(s, 60), d).filter((x) => x.instance.sourceKind === "basicAttack");
    assert.ok(basics.length >= 1, "the Operative's attack landed");
    for (const b of basics) assert.equal(b.amount, 50, "the Operative's basic attack is unchanged");
  }
});

// Rule 2: areaDroneHits.

test("areaDroneHits: a nova on fewer or as many Drones as hits deals the full amount; the caster's own Drones are not counted", () => {
  const one = withRules({ areaDroneHits: 2 });
  const lone = laneCrowd(one, 1);
  equip(one, A, [active("nova", [{ block: "del.nova", radius: 6, effects: [HIT_50] }])]);
  assert.deepEqual(amounts(cast(one, A, "nova").log, lone.drones[0]), [50], "one Drone, two hits: full damage");

  const s = withRules({ areaDroneHits: 2 });
  const { drones, op } = laneCrowd(s, 2);
  const own = [pinned(s, 0, 34, 16.4), pinned(s, 0, 34, 17.6)];
  equip(s, A, [active("nova", [{ block: "del.nova", radius: 6, effects: [HIT_50] }])]);
  const log = cast(s, A, "nova").log;
  assert.deepEqual(drones.map((d) => amounts(log, d)), [[50], [50]], "two enemy Drones, two hits: full damage although four Drones stand inside");
  assert.deepEqual(own.map((d) => amounts(log, d)), [[], []], "the caster's own Drones are neither hit nor counted");
  assert.deepEqual(amounts(log, op), [50]);
});

test("areaDroneHits: a nova on more Drones than hits shares the hits' worth; Operative, neutral and structure take the full amount", () => {
  for (const hits of [2, 1, 0]) {
    const s = withRules({ areaDroneHits: hits });
    const { drones, op, stray, tower } = mixedCrowd(s, 4);
    equip(s, A, [NOVA_ALL]);
    const log = cast(s, A, "nova").log;
    // Four Drones: 2 hits give each 50 * 2 / 4, 1 hit gives each 50 / 4, and 0 (off) gives each the full 50.
    const each = hits === 0 ? 50 : (50 * hits) / 4;
    assert.deepEqual(drones.map((d) => amounts(log, d)), [[each], [each], [each], [each]], `hits ${hits}`);
    assert.deepEqual(amounts(log, op), [50], `hits ${hits}: the Operative is not counted and takes the full amount`);
    assert.deepEqual(amounts(log, stray), [50], `hits ${hits}: the neutral likewise`);
    assert.deepEqual(amounts(log, tower), [25], `hits ${hits}: the structure takes its usual 0.5`);
  }
});

test("areaDroneHits: circle, telegraph, cone and line area share the same way, and are untouched when off", () => {
  const areas: [string, unknown, CastOptions, number][] = [
    ["del.circle", { block: "del.circle", range: 9, radius: 3, effects: [HIT_50] }, { x: 40, y: 17 }, 0],
    ["del.circle with a delay (telegraph)", { block: "del.circle", range: 9, radius: 3, delay: 0.5, effects: [HIT_50] }, { x: 40, y: 17 }, 30],
    ["del.cone", { block: "del.cone", range: 7, angle: 90, effects: [HIT_50] }, { x: 50, y: 17 }, 0],
    ["del.line_area", { block: "del.line_area", range: 7, width: 2, effects: [HIT_50] }, { x: 50, y: 17 }, 0],
  ];
  for (const [name, delivery, aim, after] of areas) {
    for (const hits of [2, 0]) {
      const s = withRules({ areaDroneHits: hits });
      const { drones, op } = laneCrowd(s, 4);
      equip(s, A, [active("area", [delivery])]);
      const log = cast(s, A, "area", aim, after).log;
      const each = hits === 0 ? 50 : 25;
      assert.deepEqual(drones.map((d) => amounts(log, d)), [[each], [each], [each], [each]], `${name}, hits ${hits}`);
      assert.deepEqual(amounts(log, op), [50], `${name}, hits ${hits}: the Operative takes the full amount`);
    }
  }
});

test("areaDroneHits: every pulse of a zone is one hit, shared among the Drones inside at that pulse", () => {
  const pool = active("pool", [{ block: "del.circle", range: 9, radius: 0.5, atPoint: [{ block: "wld.zone", radius: 3, seconds: 1, interval: 0.5, effects: [HIT_50] }] }]);
  const s = withRules({ areaDroneHits: 2 });
  const { drones, op } = laneCrowd(s, 4);
  equip(s, A, [pool]);
  // A lifetime of 1 s with pulses every 0.5 s: two pulses, the first at once.
  let log = cast(s, A, "pool", { x: 40, y: 17 }, 7).log;
  assert.deepEqual(drones.map((d) => amounts(log, d)), [[25], [25], [25], [25]], "first pulse: four Drones share two hits");
  assert.deepEqual(amounts(log, op), [50]);
  hit(s, drones[3], 9999, operative(s, A));
  log = runLog(s, 30);
  const second = drones.slice(0, 3).map((d) => amounts(log, d));
  for (const a of second) assert.ok(a.length === 1 && near(a[0], (50 * 2) / 3), `second pulse: three Drones share two hits, got ${a}`);
  assert.deepEqual(amounts(log, drones[3]), [], "the dead Drone is out");
  assert.deepEqual(amounts(log, op), [50]);
  assert.equal(s.world.entities.filter((e) => e.kind === "zone").length, 0, "the zone is gone after its two pulses");

  const off = withRules({ areaDroneHits: 0 });
  const plain = laneCrowd(off, 4);
  equip(off, A, [pool]);
  log = cast(off, A, "pool", { x: 40, y: 17 }, 40).log;
  assert.deepEqual(plain.drones.map((d) => amounts(log, d)), [[50, 50], [50, 50], [50, 50], [50, 50]], "off: every pulse deals the full amount");
});

test("areaDroneHits: in an area that touches both sides only enemy Drones count and share; own Drones are left out", () => {
  const nova = active("any", [{ block: "del.nova", radius: 6, side: "any", effects: [HIT_50] }]);
  for (const [enemies, each] of [
    [2, 50],
    [4, 25],
  ] as const) {
    const s = withRules({ areaDroneHits: 2 });
    const { drones } = laneCrowd(s, enemies);
    const own = [pinned(s, 0, 34, 16.4), pinned(s, 0, 34, 17.6)];
    equip(s, A, [nova]);
    const log = cast(s, A, "any").log;
    // Two own Drones counted as well would give 50 * 2 / 4 and 50 * 2 / 6.
    assert.deepEqual(
      drones.map((d) => amounts(log, d)),
      drones.map(() => [each]),
      `${enemies} enemy and 2 own Drones, two hits: each enemy Drone takes ${each}`,
    );
    assert.deepEqual(own.map((d) => amounts(log, d)), [[], []], "the own Drones are touched but take no damage (no friendly fire)");
  }
});

test("areaDroneHits: a nested area inherits the Drone's share and overlapping areas hit each Operative once", () => {
  // The outer nova takes Drones only; each Drone it hits sets off a nova of 1.5 m around itself that takes
  // Operatives only. Team B's Operative stands within reach of two of the four Drones.
  const chain = active("chain", [
    { block: "del.nova", radius: 6, affects: ["drone"], effects: [HIT_50, { block: "del.nova", radius: 1.5, affects: ["operative"], effects: [HIT_50] }] },
  ]);
  for (const hits of [2, 0]) {
    const s = withRules({ areaDroneHits: hits });
    const { drones, op } = laneCrowd(s, 4);
    equip(s, A, [chain]);
    const log = cast(s, A, "chain").log;
    const share = hits === 0 ? 1 : 0.5;
    assert.deepEqual(drones.map((d) => amounts(log, d)), drones.map(() => [50 * share]), `hits ${hits}: the Drones`);
    assert.deepEqual(amounts(log, op), [50 * share], `hits ${hits}: overlapping explosions keep the Drone share and apply it once`);
  }
});

test("areaDroneHits and programDroneDamageFactor multiply", () => {
  const s = withRules({ areaDroneHits: 2, programDroneDamageFactor: 0.5 });
  const { drones, op } = laneCrowd(s, 4);
  equip(s, A, [active("nova", [{ block: "del.nova", radius: 6, effects: [HIT_50] }])]);
  const log = cast(s, A, "nova").log;
  assert.deepEqual(drones.map((d) => amounts(log, d)), [[12.5], [12.5], [12.5], [12.5]], "50 * 2 / 4 * 0.5");
  assert.deepEqual(amounts(log, op), [50]);
});

// Rule 3: structureSplashRadius and structureSplashShare.

/**
 * Team A's outer Node at (30, 20) with team B Drones in front of it: the nearest at (36, 20) is the Node's
 * target. Around it: one Drone 2 m away, a ranged Drone 2.6 m away, one 3.25 m away (centre beyond 3 m, edge
 * within), one 3.5 m away (edge beyond 3 m), a Drone of team A 2 m away and team B's Operative 2.1 m away.
 */
function towerCrowd(s: Scene): Record<string, Entity> {
  const op = operative(s, B);
  place(s, op, 34.5, 21.5);
  return {
    tower: structure(s, "A.mid.outer"),
    primary: pinned(s, 1, 36, 20),
    near: pinned(s, 1, 38, 20),
    ranged: pinned(s, 1, 36, 22.6, "ranged"),
    edge: pinned(s, 1, 36, 16.75),
    far: pinned(s, 1, 39.5, 20),
    own: pinned(s, 0, 37.2, 21.6),
    op,
  };
}

test("structureSplashRadius: a tower shot on a Drone also hits that team's other Drones within the radius, for the share", () => {
  const cases: [Record<string, unknown>, number][] = [
    [{ structureSplashRadius: 3, structureSplashShare: 0.5 }, 70],
    [{ structureSplashRadius: 3 }, 140],
    [{}, 0],
  ];
  for (const [rules, splash] of cases) {
    const s = withRules(rules, { armedStructures: true });
    const u = towerCrowd(s);
    // The Node fires every 33 ticks; its shot flies 1 m per tick. In 20 ticks exactly one shot lands.
    const log = runLog(s, 20);
    const label = JSON.stringify(rules);
    assert.equal(u.tower.targetId, u.primary.id, label);
    assert.deepEqual(amounts(log, u.primary), [140], `${label}: the target takes the shot`);
    const expected = splash > 0 ? [splash] : [];
    assert.deepEqual(amounts(log, u.near), expected, `${label}: Drone 2 m away`);
    assert.deepEqual(amounts(log, u.ranged), expected, `${label}: ranged Drone 2.6 m away`);
    assert.deepEqual(amounts(log, u.edge), expected, `${label}: Drone whose edge is within the radius`);
    assert.deepEqual(amounts(log, u.far), [], `${label}: Drone whose edge is outside the radius`);
    assert.deepEqual(amounts(log, u.own), [], `${label}: a Drone of the tower's own team`);
    assert.deepEqual(amounts(log, u.op), [], `${label}: the Operative next to the target`);
    if (splash > 0) assert.equal(damageTo(log, u.near)[0].instance.sourceKind, "structure");
  }
});

test("structureSplashRadius: a tower shot on an Operative splashes nothing", () => {
  const s = withRules({ structureSplashRadius: 3, structureSplashShare: 0.5 }, { armedStructures: true });
  const tower = structure(s, "A.mid.outer");
  const op = operative(s, B);
  place(s, op, 38.5, 20);
  // 2 m from the Operative, but 10.5 m from the Node: outside its range, so the Operative is the target.
  const beside = pinned(s, 1, 40.5, 20);
  const log = runLog(s, 20);
  assert.equal(tower.targetId, op.id);
  const onOp = amounts(log, op);
  assert.ok(onOp.length === 1 && near(onOp[0], (140 * 100) / 120), `the Operative takes the shot after Plating 20: ${onOp}`);
  assert.deepEqual(amounts(log, beside), [], "the Drone beside it takes nothing");
});

// Rule 4: reinforceFrontShare and reinforceDrones.

test("routeProgress: arc length of the nearest point of the route, clamped to its ends", () => {
  // An L of two legs: 10 m along x, then 10 m along y.
  const route = [0, 0, 10, 0, 10, 10];
  assert.equal(routeProgress(route, 5, 0), 5, "on the first leg");
  assert.equal(routeProgress(route, 5, 3), 5, "beside the first leg");
  assert.equal(routeProgress(route, 10, 4), 14, "on the second leg");
  assert.equal(routeProgress(route, 13, 7), 17, "beside the second leg");
  assert.equal(routeProgress(route, -3, 1), 0, "before the start");
  assert.equal(routeProgress(route, 12, 15), 20, "beyond the end");
  assert.equal(routeProgress(route, 8, 2), 8, "equally near to both legs: the earlier one wins");
  assert.equal(routeProgress(route, 9, 2), 12, "nearer to the second leg");
});

test("reinforceFrontShare: an enemy Drone just past the share of the lane, measured along its own route, reinforces the team", () => {
  const s = withRules({ reinforceFrontShare: 0.5, reinforceDrones: { melee: 1, ranged: 1 } });
  const route = s.ctx.routes[1][0];
  const half = routeLength(route) / 2;
  const [x0, y0] = pointAt(route, half - 0.5);
  const d = pinned(s, 1, x0, y0);
  assert.ok(near(routeProgress(route, d.x, d.y), half - 0.5, 1e-6));
  assert.equal(reinforced(s.ctx, s.world, 0, 0), false, "half a metre short of the middle");
  const [x1, y1] = pointAt(route, half + 0.5);
  place(s, d, x1, y1);
  assert.equal(reinforced(s.ctx, s.world, 0, 0), true, "half a metre past the middle");
  assert.equal(reinforced(s.ctx, s.world, 1, 0), false, "a team's own Drone does not reinforce it");
  d.alive = false;
  assert.equal(reinforced(s.ctx, s.world, 0, 0), false, "a dead Drone does not count");
  // With no extra Drones configured there is nothing to reinforce with, however deep the enemy stands.
  const bare = withRules({ reinforceFrontShare: 0.5 });
  pinned(bare, 1, x1, y1);
  assert.equal(reinforced(bare.ctx, bare.world, 0, 0), false, "reinforceDrones all 0");
});

test("reinforceFrontShare: the wave created while an enemy Drone is deep carries the extra Drones; shallow or off it does not", () => {
  const rules = { reinforceFrontShare: 0.5, reinforceDrones: { melee: 2, ranged: 0 } };
  const waveWith = (waveRules: Record<string, unknown>, share: number): [string[], string[]] => {
    const s = withRules(waveRules, { waves: true });
    const route = s.ctx.routes[1][0];
    const [x, y] = pointAt(route, share * routeLength(route));
    pinned(s, 1, x, y);
    const fromId = s.world.nextId;
    run(s, s.ctx.rules.drones.firstWave + 1);
    assert.equal(s.world.lanes[0].wavesSpawned, 1);
    return newDrones(s, fromId);
  };
  const deep = waveWith(rules, 0.75);
  assert.deepEqual(deep[0], ["melee", "melee", "melee", "melee", "melee", "ranged", "ranged", "ranged"], "team A gets 2 extra melee and 0 ranged");
  assert.deepEqual(deep[1], WAVE, "team B is not reinforced");
  assert.deepEqual(waveWith(rules, 0.25), [WAVE, WAVE], "an enemy Drone a quarter down the lane is not deep enough");
  assert.deepEqual(waveWith({}, 0.75), [WAVE, WAVE], "off, the deep Drone changes nothing");
  assert.deepEqual(waveWith({ reinforceDrones: { melee: 1, ranged: 1 } }, 0.75), [WAVE, WAVE], "extra Drones listed but reinforceFrontShare 0: still nothing");
});

test("reinforceFrontShare: both teams can be reinforced in the same wave, with the configured types in a fixed order", () => {
  const s = withRules({ reinforceFrontShare: 0.5, reinforceDrones: { siege: 1, ranged: 0, melee: 1 } }, { waves: true });
  assert.deepEqual(s.ctx.rules.reinforce, [
    { type: "melee", count: 1 },
    { type: "siege", count: 1 },
  ]);
  for (const team of [0, 1] as const) {
    const route = s.ctx.routes[team][0];
    const [x, y] = pointAt(route, 0.75 * routeLength(route));
    pinned(s, team, x, y);
  }
  const fromId = s.world.nextId;
  run(s, s.ctx.rules.drones.firstWave + 1);
  const both = ["melee", "melee", "melee", "melee", "ranged", "ranged", "ranged", "siege"];
  assert.deepEqual(newDrones(s, fromId), [both, both]);
});

// Rule 5: droneStructureDamageFactor.

test("droneStructureDamageFactor: a Drone's attack on a structure is scaled; on a Drone, and an Operative's attack, are not", () => {
  for (const factor of [0.5, 1]) {
    const s = withRules({ droneStructureDamageFactor: factor });
    const outer = structure(s, "B.mid.outer");
    const melee = turret(s, 0, 48.2, 20);
    const ranged = turret(s, 0, 44, 21.5, "ranged");
    // Far from the Node: a team A Drone next to a harmless team B Drone.
    const brawler = turret(s, 0, 24, 17);
    const victim = pinned(s, 1, 25.2, 17);
    place(s, operative(s, A), 44, 17);
    orderAttack(s, A, outer);
    const log = runLog(s, 70);
    const checks: [string, number[], number][] = [
      ["melee Drone on the Node", amountsFrom(log, outer, melee), 12 * factor],
      ["ranged Drone on the Node", amountsFrom(log, outer, ranged), 20 * factor],
      ["Operative on the Node", amountsFrom(log, outer, operative(s, A)), 50],
      ["melee Drone on a Drone", amountsFrom(log, victim, brawler), 12],
    ];
    for (const [what, list, each] of checks) {
      assert.ok(list.length >= 1, `factor ${factor}: ${what} landed at least once`);
      for (const a of list) assert.equal(a, each, `factor ${factor}: ${what}`);
    }
  }
});

// Rule 5b: droneOperativeDamageFactor (balance round 3).

test("droneOperativeDamageFactor: a lane Drone's attack on an Operative is scaled; on a Drone it is not", () => {
  for (const factor of [0.75, 1]) {
    const s = withRules({ droneOperativeDamageFactor: factor });
    const melee = turret(s, 1, 40, 17);
    const ranged = turret(s, 1, 44, 21, "ranged");
    const target = operative(s, A);
    place(s, target, 40.9, 17);
    const brawler = turret(s, 0, 24, 17);
    const victim = pinned(s, 1, 25.2, 17);
    const log = runLog(s, 70);
    // Before the target's Plating: the factor scales the attack, mitigation follows as for every hit.
    const raw = (t: Entity, by: Entity): number[] => damageTo(log, t).filter((d) => d.instance.attackerId === by.id).map((d) => d.instance.amount);
    const checks: [string, number[], number][] = [
      ["melee Drone on an Operative", raw(target, melee), 12 * factor],
      ["ranged Drone on an Operative", raw(target, ranged), 20 * factor],
      ["melee Drone on a Drone", raw(victim, brawler), 12],
    ];
    for (const [what, list, each] of checks) {
      assert.ok(list.length >= 1, `factor ${factor}: ${what} landed at least once`);
      for (const a of list) assert.ok(Math.abs(a - each) < 1e-9, `factor ${factor}: ${what}: ${a} against ${each}`);
    }
  }
});

// Rule 6: loneStructureCooldownFactor and guardRange.

/**
 * Team A's outer Node at (30, 20) as the only structure that shoots, with whatever `stage` places in front of it.
 * Runs 120 ticks and returns the ticks between the launches of the Node's shots at `stage`'s target, read from
 * the launch tick that every damage instance carries.
 */
function towerGaps(waveRules: Record<string, unknown>, stage: (s: Scene) => Entity): number[] {
  const s = withRules(waveRules);
  const tower = structure(s, "A.mid.outer");
  tower.atkDamage = s.ctx.rules.structures.outer.attack.damage;
  assert.equal(tower.atkCooldown, 33, "0.9 attacks per second at 30 ticks per second");
  const target = stage(s);
  const log = runLog(s, 120);
  assert.equal(tower.targetId, target.id, "the Node shoots the staged target");
  const ticks = damageTo(log, target)
    .filter((d) => d.instance.attackerId === tower.id)
    .map((d) => d.instance.tick);
  return ticks.slice(1).map((t, i) => t - ticks[i]);
}

/** An enemy Drone at (36, 20), 6 m from the Node, that survives every shot of the test. */
function sturdyDrone(s: Scene): Entity {
  const d = pinned(s, 1, 36, 20);
  d.maxHp = 1000000;
  d.hp = d.maxHp;
  return d;
}

/**
 * Stages the sturdy enemy Drone and a Drone of the Node's own team on the lane, `dx` metres from the Node's centre
 * along x (negative towards its own base); the guard's edge is 0.4 m nearer. A dead guard is staged with
 * `alive` false.
 */
function guarded(dx: number, alive = true): (s: Scene) => Entity {
  return (s) => {
    pinned(s, 0, 30 + dx, 20).alive = alive;
    return sturdyDrone(s);
  };
}

// 33 ticks times 0.5 is 16.5, rounded to 17. In 120 ticks the Node launches 7 shots alone and 4 at its normal rate.
const FAST = [17, 17, 17, 17, 17, 17];
const NORMAL = [33, 33, 33];

test("loneStructureCooldownFactor: a structure with no own Drone within the guard range shoots Drones faster", () => {
  const lone = { loneStructureCooldownFactor: 0.5 };
  assert.deepEqual(towerGaps(lone, sturdyDrone), FAST, "no own Drone anywhere");
  // Guard range 12 m, centre to edge: a Drone of radius 0.4 counts up to 12.4 m from the Node's centre.
  assert.deepEqual(towerGaps(lone, guarded(12.3)), NORMAL, "an own Drone whose edge is inside the guard range");
  assert.deepEqual(towerGaps(lone, guarded(12.5)), FAST, "an own Drone whose edge is just outside");
  assert.deepEqual(towerGaps(lone, guarded(12.3, false)), FAST, "a dead own Drone does not guard");
  const short = { loneStructureCooldownFactor: 0.5, guardRange: 5 };
  assert.deepEqual(towerGaps(short, guarded(12.3)), FAST, "guard range 5 m: the Drone at 12.3 m is too far");
  assert.deepEqual(towerGaps(short, guarded(-5.3)), NORMAL, "guard range 5 m: a Drone 5.3 m away guards");
});

test("loneStructureCooldownFactor: shots at an Operative keep their rate; off, nothing changes", () => {
  const atOperative = (s: Scene): Entity => {
    const op = operative(s, B);
    place(s, op, 38.5, 20);
    return op;
  };
  assert.deepEqual(towerGaps({ loneStructureCooldownFactor: 0.5 }, atOperative), NORMAL, "a lone Node shooting an Operative");
  assert.deepEqual(towerGaps({ loneStructureCooldownFactor: 1 }, sturdyDrone), NORMAL, "factor 1 with no own Drone near");
  assert.deepEqual(towerGaps({}, sturdyDrone), NORMAL, "every wave rule off");
});

// Defaults.

// balance.json switches on one wave rule, areaDroneHits 1: the provisional recommendation of balance round 1
// (areas share their damage among Drones). Setting it to 0 switches it off. Every other wave rule ships off.
// Balance round 3: lane Drones deal 85 % to Operatives (in play they were a little too strong).
const SHIPPED = { ...WAVE_RULES_OFF, areaDroneHits: 1, droneOperativeDamageFactor: 0.85 };

test("defaults: balance.json ships areaDroneHits 1, Drones at 85 % on Operatives and every other wave rule off, and so does every mode", () => {
  const balance = loadBalance();
  const map = tinyMap();
  const ctx = createContext(map, balance, { maps: [map.id], teamSize: 2, windowTicks: 3, automation: "scripted" });
  assert.equal(WAVE_RULES_OFF.loneStructureCooldownFactor, 1);
  assert.equal(WAVE_RULES_OFF.guardRange, 12);
  assert.deepEqual({ ...ctx.rules.waves, reinforceDrones: {} }, SHIPPED, "everything but reinforceDrones as shipped");
  assert.deepEqual(Object.keys(ctx.rules.waves.reinforceDrones).sort(), ["melee", "ranged", "siege"], "reinforceDrones lists every Drone type, so an override can set any of them");
  assert.equal(ctx.rules.waves.reinforceFrontShare, 0, "they stay inert because reinforceFrontShare is 0");
  for (const [id, mode] of Object.entries(loadModes())) {
    const waves = compileRules(mergeBalance(balance, mode.balanceOverrides)).waves;
    assert.deepEqual({ ...waves, reinforceDrones: {} }, SHIPPED, `mode ${id}`);
  }
  const off = compileRules(mergeBalance(balance, { waveRules: { areaDroneHits: 0, droneOperativeDamageFactor: 1 } })).waves;
  assert.deepEqual({ ...off, reinforceDrones: {} }, WAVE_RULES_OFF, "areaDroneHits 0 and the factor 1 switch the shipped rules off");
});

test("defaults: as shipped, one area hit deals one Drone's worth among the enemy Drones it touches", () => {
  const s = scene();
  const { drones, op } = laneCrowd(s, 4);
  equip(s, A, [active("nova", [{ block: "del.nova", radius: 6, effects: [HIT_50] }])]);
  const log = cast(s, A, "nova").log;
  assert.deepEqual(drones.map((d) => amounts(log, d)), [[12.5], [12.5], [12.5], [12.5]], "50 / 4 each");
  assert.deepEqual(amounts(log, op), [50]);
});

test("defaults: a balance without the waveRules block compiles to exactly WAVE_RULES_OFF", () => {
  const bare: BalanceData = { ...loadBalance() };
  delete bare.waveRules;
  const rules = compileRules(bare);
  assert.deepEqual(rules.waves, WAVE_RULES_OFF);
  assert.deepEqual(rules.reinforce, []);
  // The compiled rules have their own copy of reinforceDrones.
  rules.waves.reinforceDrones.melee = 5;
  assert.deepEqual(WAVE_RULES_OFF.reinforceDrones, {}, "changing the compiled rules leaves WAVE_RULES_OFF alone");
});

test("defaults: mergeBalance refuses unknown wave rules and accepts every Drone type under reinforceDrones", () => {
  assert.throws(() => mergeBalance(loadBalance(), { waveRules: { areaDroneHit: 1 } }), /override of unknown value balance\.waveRules\.areaDroneHit/);
  assert.throws(() => mergeBalance(loadBalance(), { waveRules: { reinforceDrones: { boss: 1 } } }), /override of unknown value balance\.waveRules\.reinforceDrones\.boss/);
  // The keys come from balance.json; the counts are all set here.
  const patched = mergeBalance(loadBalance(), { waveRules: { reinforceDrones: { melee: 0, ranged: 0, siege: 1 } } });
  assert.deepEqual(compileRules(patched).reinforce, [{ type: "siege", count: 1 }], "siege reinforcement set through an override");
});

// Determinism.

const ALL_ON = {
  programDroneDamageFactor: 0.5,
  areaDroneHits: 1,
  structureSplashRadius: 3,
  structureSplashShare: 0.5,
  reinforceFrontShare: 0.5,
  reinforceDrones: { melee: 1, ranged: 1, siege: 0 },
  droneStructureDamageFactor: 0.5,
  loneStructureCooldownFactor: 0.5,
  guardRange: 12,
};

/**
 * A match on the test map without commands, waves on and structures armed, with every wave rule off except the
 * given ones (all off for null); the state hash every 500 ticks.
 */
function match(waveRules: Record<string, unknown> | null, seed: number, ticks: number): { hashes: string[]; scene: Scene } {
  const s = withRules(waveRules ?? {}, { waves: true, armedStructures: true, seed });
  const hashes: string[] = [];
  for (let i = 0; i < ticks; i++) {
    step(s.ctx, s.world);
    if (s.world.tick % 500 === 0) hashes.push(hashWorld(s.world));
  }
  return { hashes, scene: s };
}

test("determinism: with the wave rules on, the same seed gives the same hashes; rules that act without players change them", () => {
  const seed = 7;
  // Long enough for every rule to act: without players the mirrored waves hold each other in the middle of the
  // lane for minutes, and a front past the middle or a structure without its own Drones comes late (tick 7000).
  const ticks = 7500;
  const first = match(ALL_ON, seed, ticks);
  const second = match(ALL_ON, seed, ticks);
  assert.equal(first.hashes.length, 15);
  assert.deepEqual(first.hashes, second.hashes);
  const off = match(null, seed, ticks);
  const last = (h: string[]): string => h[h.length - 1];
  assert.ok(off.scene.world.structures.some((s) => s.hp < s.maxHp), "without the rules, Drones reach a structure in this time");
  assert.notEqual(last(first.hashes), last(off.hashes), "all switches on");
  for (const rules of [
    { droneStructureDamageFactor: 0.5 },
    { structureSplashRadius: 3, structureSplashShare: 0.5 },
    { reinforceFrontShare: 0.5, reinforceDrones: { melee: 1, ranged: 1 } },
    { loneStructureCooldownFactor: 0.5 },
  ]) {
    assert.notDeepEqual(match(rules, seed, ticks).hashes, off.hashes, JSON.stringify(rules));
  }
  // Without Programs in play these two have nothing to act on.
  for (const rules of [{ programDroneDamageFactor: 0.5 }, { areaDroneHits: 1 }]) {
    assert.deepEqual(match(rules, seed, ticks).hashes, off.hashes, JSON.stringify(rules));
  }
});
