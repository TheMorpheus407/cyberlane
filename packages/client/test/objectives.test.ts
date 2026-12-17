// The objectives as the client reads them (src/game/objectives.ts): pickups, buffs on Operatives, Sensors, the
// Relay, the Wrecker and its mech, camps, the announcements and the minimap's marks, from views of the real core.
// The information tests compare two worlds that differ only in what team A cannot see: what the client would draw,
// announce or put on the minimap for team A must not differ.
import assert from "node:assert/strict";
import { test } from "node:test";
import type { EntityView, MapData, PlayerView } from "@cyberlane/protocol";
import { loadContent } from "@cyberlane/league";
import type { Entity, MatchContext, World } from "@cyberlane/sim";
import { applyDamage, buildPlayerView, createContext, createWorld, dropPickup, getEntity, grantBuff, mergeBalance, refreshDerived, step } from "@cyberlane/sim";
import district from "../../../content/maps/district.json" with { type: "json" };
import type { ObjectiveRules, WorldState } from "../src/game/objectives.ts";
import { announcementsOf, CampMemory, clockOf, minimapMarks, objectiveRules, worldStateFromView } from "../src/game/objectives.ts";

const content = loadContent("district", "4v4");
const map = district as unknown as MapData;
const A = 0;
const A2 = 1;
const B = 4;
const B2 = 5;
const RELAY = { x: 120, y: 47 };
const PIT = { x: 120, y: 103 };

interface Scene {
  ctx: MatchContext;
  world: World;
  rules: ObjectiveRules;
  memory: [CampMemory, CampMemory];
}

/** District with both objectives in play from the first second and the waves held back. */
function scene(extra: Record<string, unknown> = {}): Scene {
  const balance = mergeBalance(content.balance, { objectives: { relay: { firstSeconds: 1 }, wrecker: { firstSpawnSeconds: 1, respawnSeconds: 100 } }, drones: { firstWaveSeconds: 100000 }, ...extra });
  const ctx = createContext(content.map, balance, content.mode, content.pricing);
  const world = createWorld(ctx, 7);
  for (const s of world.structures) s.atkDamage = 0;
  return { ctx, world, rules: objectiveRules(balance), memory: [new CampMemory(), new CampMemory()] };
}

function op(s: Scene, seat: number): Entity {
  return getEntity(s.world, s.world.players[seat].entityId) as Entity;
}

function place(s: Scene, e: Entity, x: number, y: number): void {
  e.x = x;
  e.y = y;
  e.prevX = x;
  e.prevY = y;
  e.path = [];
  e.pathIdx = 0;
  refreshDerived(s.ctx, s.world);
}

function run(s: Scene, ticks: number): void {
  for (let i = 0; i < ticks; i++) step(s.ctx, s.world);
}

function hit(s: Scene, target: Entity, amount: number, attacker: Entity): void {
  applyDamage(s.ctx, s.world, target, { targetId: target.id, amount, type: "override", sourceKind: attacker.kind === "operative" ? "basicAttack" : "drone", attackerId: attacker.id, attackerTeam: attacker.team, attackerSeat: attacker.seat, programId: null, tick: s.world.tick });
}

function give(s: Scene, seat: number, name: string, seconds = 120): void {
  grantBuff({ ctx: s.ctx, world: s.world } as Parameters<typeof grantBuff>[0], s.world.players[seat], name, s.world.tick + seconds * 30);
  run(s, 2);
}

function view(s: Scene, seat: number): PlayerView {
  return buildPlayerView(s.ctx, s.world, seat);
}

/** Steps one tick at a time until the view of seat A meets `pred` (events last one window); the views of A and B. */
function until(s: Scene, pred: (v: PlayerView) => boolean, max: number): Record<number, PlayerView> {
  for (let i = 0; i < max; i++) {
    run(s, 1);
    const a = view(s, A);
    if (pred(a)) return { [A]: a, [B]: view(s, B) };
  }
  throw new Error(`condition not met within ${max} ticks`);
}

/** What the client derives for a seat: the world state (the fog is not needed: camps fall back to memory). */
function state(s: Scene, seat: number, v = view(s, seat)): WorldState {
  return worldStateFromView(v, map, s.memory[seat < 4 ? 0 : 1], s.rules, () => false);
}

/** Everything the client would draw, announce or mark from one view, as one string. */
function derived(s: Scene, seat: number): string {
  const v = view(s, seat);
  const st = state(s, seat, v);
  return JSON.stringify({ st, marks: minimapMarks(st, 30), said: announcementsOf(v.events, v.team, map) });
}

test("the published numbers: buff lengths, the camps' return per type, OVERCLOCK's boosts read from its definition", () => {
  const r = objectiveRules(content.balance);
  assert.deepEqual(r.buffTicks, { ESCORT: 3600, BITE: 3600, OVERCLOCK: 3600 });
  assert.deepEqual([r.respawnTicks, r.respawnByType?.discs, r.pickupTicks], [2700, 4500, 900]);
  assert.deepEqual(r.overclock, { regen: 1, recharge: 0.3 }, "the bar's tag says what the definition does");
  assert.deepEqual([r.relayFirstTick, r.relayLockTicks, r.relayIncomePerSecond, r.wreckerLeash, r.wreckerRespawnTicks], [3600, 2700, 0.5, 10.5, 9000]);
});

test("pickups: a camp's fresh drop with the time it lies and the time it gives; a holder's dropped buff runs on", () => {
  const s = scene();
  run(s, 30 * 30 + 1);
  const a = op(s, A);
  const index = s.ctx.map.camps.findIndex((c) => c.buff === "BITE" && c.side === "A");
  const camp = s.ctx.map.camps[index];
  place(s, a, camp.x + 4, camp.y);
  for (const id of s.world.camps[index].members) hit(s, getEntity(s.world, id) as Entity, 9999, a);
  run(s, 1);
  let st = state(s, A);
  assert.equal(st.pickups.length, 1);
  const p = st.pickups[0];
  assert.deepEqual([p.buff, p.x, p.y, p.dropped, p.gives], ["BITE", camp.x, camp.y, false, 120 * 30]);
  assert.equal(p.expiresIn, 30 * 30 - 1, "it lies 30 s");
  assert.ok(p.left > 0.99 && p.left <= 1);
  // The camp is known as cleared, back when its respawn time after the drop has passed (buff camps: 150 s).
  const c = st.camps.find((x) => x.id === camp.id);
  assert.equal(c?.phase, "cleared");
  assert.equal(c?.respawnTick, s.world.tick - 1 + 150 * 30);
  // The holder of BITE dies far from the camp: its buff falls with what was left, and the clock runs on.
  const b = op(s, B);
  place(s, a, 120, 62);
  place(s, b, 124, 62);
  give(s, A, "BITE", 40);
  hit(s, a, 99999, b);
  run(s, 1);
  // Team A's holder is offline and nobody of team A sees the place: team B, standing there, sees the drop.
  assert.equal(state(s, A).pickups.some((x) => x.dropped), false, "team A does not see where its holder fell");
  st = state(s, B);
  const dropped = st.pickups.find((x) => x.dropped);
  assert.ok(dropped, "the dropped buff lies where its holder died");
  assert.equal(dropped.buff, "BITE");
  assert.ok(dropped.gives < 40 * 30 && dropped.gives > 38 * 30, `it gives what was left (${dropped.gives})`);
  assert.ok(dropped.expiresIn <= 30 * 30 && dropped.expiresIn >= 30 * 30 - 3, `it lies no longer than a camp's pickup (${dropped.expiresIn})`);
  run(s, 60);
  const later = state(s, B).pickups.find((x) => x.dropped);
  assert.equal(later?.gives, dropped.gives - 60, "its time runs on the ground");
  const marks = minimapMarks(state(s, B), 30).filter((m) => m.kind === "pickup");
  assert.ok(marks.some((m) => m.kind === "pickup" && m.dropped), "the minimap marks it as dropped");
});

test("buffs on Operatives: own and allied always, enemies only while seen, with their time left", () => {
  const s = scene();
  run(s, 31);
  place(s, op(s, A), 60, 75);
  place(s, op(s, A2), 64, 75);
  place(s, op(s, B), 180, 75);
  give(s, A, "BITE");
  give(s, A2, "OVERCLOCK", 60);
  give(s, B, "ESCORT");
  let st = state(s, A);
  assert.deepEqual(st.ownBuffs.map((b) => b.buff), ["BITE"]);
  assert.deepEqual(
    st.carriers.map((c) => [c.unitId === view(s, A).self.id ? "self" : "ally", c.buff]).sort(),
    [
      ["ally", "OVERCLOCK"],
      ["self", "BITE"],
    ],
  );
  const oc = st.carriers.find((c) => c.buff === "OVERCLOCK");
  assert.ok(oc && oc.left > 0.49 && oc.left <= 0.5, "60 s of 120 s left");
  assert.ok(!st.carriers.some((c) => c.team === "B"), "the enemy's ESCORT is unknown while it is not seen");
  assert.ok(!st.sensors.some((x) => x.team === "B"), "and so are its Sensors");
  // The enemy comes into sight.
  place(s, op(s, B), 70, 75);
  run(s, 2);
  st = state(s, A);
  const enemy = st.carriers.find((c) => c.team === "B");
  assert.equal(enemy?.buff, "ESCORT");
  const sensors = st.sensors.filter((x) => x.team === "B");
  assert.equal(sensors.length, 2, "its Sensors are seen with it");
  assert.ok(sensors.every((x) => x.holderId === enemy?.unitId && !x.detects && x.maxIntegrity === 150), "they name their seen holder; that they detect is told to their own team only");
  const own = state(s, B).sensors.filter((x) => x.team === "B");
  assert.ok(own.every((x) => x.detects), "team B knows its Sensors detect");
});

test("the Relay: closed until its start, a capture seen at the mast, the holder and its lock public, announced to both", () => {
  const s = scene({ objectives: { relay: { firstSeconds: 10 }, wrecker: { firstSpawnSeconds: 1 } } });
  run(s, 30);
  let r = state(s, A).relay;
  assert.ok(r);
  assert.deepEqual([r.up, r.opensAt, r.owner, r.capturing], [false, 300, null, null]);
  const closed = minimapMarks(state(s, A), 30).find((m) => m.kind === "relay");
  assert.equal(closed?.kind === "relay" ? closed.opensIn : -1, 9, "the minimap counts down to its opening");
  run(s, 300 - s.world.tick);
  place(s, op(s, A), RELAY.x - 2, RELAY.y);
  run(s, 4 * 30);
  r = state(s, A).relay;
  assert.ok(r && r.up && r.capturing === "A" && r.progress !== null && r.progress > 0.45 && r.progress < 0.55, `capturing, half way (${r?.progress})`);
  const enemy = state(s, B).relay;
  assert.deepEqual([enemy?.visible, enemy?.capturing, enemy?.progress], [false, null, null], "team B does not see the mast: it knows nothing of the capture");
  const views = until(s, (v) => v.events.some((e) => e.type === "objective"), 200);
  for (const seat of [A, B]) {
    const v = views[seat];
    const st = state(s, seat, v);
    assert.equal(st.relay?.owner, "A", "the holder is public");
    assert.ok(st.relay?.lockedUntil !== null && (st.relay?.lockedUntil ?? 0) > s.world.tick, "and its lock");
    const said = announcementsOf(v.events, v.team, map);
    assert.equal(said.length, 1);
    assert.equal(said[0].text, seat === A ? "Your team holds the Relay" : "The enemy took the Relay");
    assert.deepEqual([said[0].team, said[0].at], ["A", RELAY]);
  }
  const mark = minimapMarks(state(s, B), 30).find((m) => m.kind === "relay");
  assert.deepEqual(mark, { kind: "relay", x: RELAY.x, y: RELAY.y, owner: "A", locked: true, capturing: null, progress: null, opensIn: null });
});

test("the Wrecker: its return public, its fight seen only at the pit, the take announced with its lane, the mech a Drone of its team", () => {
  const s = scene({ objectives: { relay: { firstSeconds: 1 }, wrecker: { firstSpawnSeconds: 5, respawnSeconds: 100 } } });
  run(s, 30);
  let w = state(s, A).wrecker;
  assert.deepEqual([w?.up, w?.respawnTick, w?.seen], [false, 150, null], "before its first spawn: when it stands is public");
  assert.equal(clockOf((w?.respawnTick ?? 0) - s.world.tick, 30), "0:04");
  const up = until(s, (v) => v.events.some((e) => e.type === "objective"), 200);
  for (const seat of [A, B]) assert.equal(announcementsOf(up[seat].events, up[seat].team, map)[0]?.text, "The Wrecker stands in its pit", "both teams hear it stands");
  const a = op(s, A);
  place(s, a, PIT.x - 4, PIT.y);
  run(s, 2);
  hit(s, getEntity(s.world, s.world.wrecker.entityId) as Entity, 100, a);
  run(s, 30);
  w = state(s, A).wrecker;
  assert.ok(w?.up && w.seen !== null && w.seen.integrity < w.seen.maxIntegrity, "team A sees it, hurt");
  assert.equal(w?.seen?.targetId, view(s, A).self.id, "and that it turned on the attacker");
  assert.deepEqual([state(s, B).wrecker?.seen, state(s, B).wrecker?.up], [null, true], "team B knows only that it stands");
  assert.equal(minimapMarks(state(s, A), 30).find((m) => m.kind === "wrecker")?.kind === "wrecker" && (minimapMarks(state(s, A), 30).find((m) => m.kind === "wrecker") as { fighting: boolean }).fighting, true);
  assert.equal((minimapMarks(state(s, B), 30).find((m) => m.kind === "wrecker") as { fighting: boolean }).fighting, false, "team B's minimap does not show the fight");
  hit(s, getEntity(s.world, s.world.wrecker.entityId) as Entity, 99999, a);
  const taken = until(s, (vv) => vv.events.some((e) => e.type === "objective"), 10);
  for (const seat of [A, B]) {
    const vv = taken[seat];
    const said = announcementsOf(vv.events, vv.team, map);
    assert.equal(said.length, 1);
    assert.equal(said[0].text, seat === A ? "Your team took the Wrecker: its mech joins the bottom lane" : "The enemy took the Wrecker: its mech comes down the bottom lane");
    assert.deepEqual([said[0].lane, said[0].at], ["bottom", { x: 120, y: 125 }]);
    const st = state(s, seat, vv);
    assert.deepEqual([st.wrecker?.up, st.wrecker?.lastTakenBy, st.wrecker?.lane], [false, "A", "bottom"]);
    assert.equal((minimapMarks(st, 30).find((m) => m.kind === "wrecker") as { returnsIn: number }).returnsIn, 100);
  }
  run(s, 5 * 30 + 1);
  const mechs = state(s, A).mechs;
  assert.equal(mechs.length, 1, "the mech sets off, seen by its team");
  assert.deepEqual([mechs[0].team, mechs[0].lane, mechs[0].maxIntegrity], ["A", "bottom", 3000]);
  assert.ok(minimapMarks(state(s, A), 30).some((m) => m.kind === "mech" && m.team === "A"));
});

test("camps: waiting before the first spawn, cleared while watched with its return tick, remembered out of sight", () => {
  const discs = map.camps.find((c) => c.type === "discs") as MapData["camps"][number];
  const rules = { firstSpawnTicks: 900, respawnTicks: 2700 };
  const ent = (id: number, x: number, y: number): EntityView => ({ id, kind: "neutral", subtype: "discs", team: "N", x, y, radius: 0.4, integrity: 100, maxIntegrity: 100, seat: -1, lane: null, targetId: null, sourceId: null, inert: false, buffs: [], expiresIn: 0, detects: false, attackCharge: 0, shield: 0, moveSpeed: 0, effects: [], disabled: false, rooted: false, casting: null, vx: 0, vy: 0, rangeLeft: 0, program: null, vision: 0, hidden: false });
  const v = (tick: number, entities: EntityView[], extra: Record<string, unknown> = {}): PlayerView => ({ tick, entities, structures: [], players: [], events: [], zones: [], objectives: [], ...extra }) as unknown as PlayerView;
  const mem = new CampMemory();
  const sees = (x: number, y: number): boolean => Math.hypot(x - discs.x, y - discs.y) < 3;
  let st = worldStateFromView(v(300, []), map, mem, rules, sees);
  assert.equal(st.camps.find((c) => c.id === discs.id)?.phase, "waiting");
  assert.equal(st.camps.find((c) => c.id === discs.id)?.respawnTick, 900);
  st = worldStateFromView(v(1500, [ent(4, discs.x, discs.y)]), map, mem, rules, sees);
  assert.equal(st.camps.find((c) => c.id === discs.id)?.phase, "up");
  st = worldStateFromView(v(1530, []), map, mem, rules, sees);
  const c = st.camps.find((x) => x.id === discs.id);
  assert.deepEqual([c?.phase, c?.respawnTick], ["cleared", 1500 + 2700]);
  st = worldStateFromView(v(2000, []), map, mem, rules, () => false);
  assert.equal(st.camps.find((x) => x.id === discs.id)?.phase, "cleared", "out of sight the team remembers");
  const far = map.camps.find((x) => x.id !== discs.id) as MapData["camps"][number];
  assert.equal(st.camps.find((x) => x.id === far.id)?.phase, "unknown");
  // A camps list in the view (a later core) wins over the inference.
  st = worldStateFromView(v(2100, [], { camps: [{ id: discs.id, alive: false, respawnTick: 6000 }] }), map, new CampMemory(), rules, () => true);
  assert.deepEqual([st.camps.find((x) => x.id === discs.id)?.phase, st.camps.find((x) => x.id === discs.id)?.respawnTick], ["cleared", 6000]);
});

// ---- information ------------------------------------------------------------------------------------------------

test("information: enemy buffs, Sensors and a pickup in the fog change nothing the client draws, announces or marks", () => {
  const x = scene();
  const y = scene();
  for (const s of [x, y]) {
    run(s, 31);
    place(s, op(s, B), 166, 60);
    place(s, op(s, B2), 170, 62);
    run(s, 2);
  }
  // Only in x: team B holds two buffs (ESCORT with its Sensors), and a pickup lies at its camp.
  give(x, B, "ESCORT");
  give(x, B2, "BITE");
  dropPickup(x.ctx, x.world, "OVERCLOCK", 148.5, 61, 0, 1);
  run(y, 4);
  for (let w = 0; w < 20; w++) {
    run(x, 3);
    run(y, 3);
    assert.equal(derived(x, A), derived(y, A), `window ${w}`);
  }
  assert.notEqual(derived(x, B), derived(y, B), "team B does know its own buffs");
  // The holder of BITE dies out of team A's sight: the drop is neither drawn nor announced for team A.
  for (const s of [x, y]) hit(s, op(s, B2), 99999, op(s, A));
  run(x, 1);
  run(y, 1);
  for (let w = 0; w < 5; w++) {
    run(x, 3);
    run(y, 3);
    assert.equal(derived(x, A), derived(y, A), `after the death, window ${w}`);
  }
});

test("information: a capture of the Relay and a fight at the Wrecker out of sight are neither drawn nor announced", () => {
  const x = scene();
  const y = scene();
  for (const s of [x, y]) run(s, 31);
  // In x team B captures the Relay and fights the Wrecker; in y the same Operatives stand just outside.
  place(x, op(x, B), RELAY.x + 3, RELAY.y);
  place(y, op(y, B), RELAY.x + 8, RELAY.y);
  for (const s of [x, y]) place(s, op(s, B2), PIT.x + 5, PIT.y);
  hit(x, getEntity(x.world, x.world.wrecker.entityId) as Entity, 300, op(x, B2));
  for (let t = 0; t < 8 * 30 - 9; t += 3) {
    run(x, 3);
    run(y, 3);
    assert.equal(derived(x, A), derived(y, A), `tick ${t}`);
  }
  assert.ok(x.world.relay.capTicks > 200 && y.world.relay.capTicks === 0, "in x the capture runs");
  assert.ok(view(x, B).objectives[0].capturingTeam === "B", "team B sees its own progress");
  // The capture completes: now team A hears it, in x only.
  const done = until(x, (v) => v.events.some((e) => e.type === "objective"), 30);
  assert.equal(announcementsOf(done[A].events, "A", map)[0]?.text, "The enemy took the Relay");
  assert.equal(state(x, A).relay?.owner, "B");
});
