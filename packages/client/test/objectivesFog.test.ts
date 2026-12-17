// The drawn fog with the vision sources of M5 against the core's own vision, at every open cell centre: an own
// Sensor of ESCORT (a vision source that sees into cover), and the Relay's area while the own team holds it (seen
// without a line of sight, except inside cover). The core's rule is systems/vision.ts: `teamSees` for the sources,
// and in `updateVision` the Relay's sight for the holder.
import assert from "node:assert/strict";
import { test } from "node:test";
import { loadContent } from "@cyberlane/league";
import type { Entity, MatchContext, World } from "@cyberlane/sim";
import { buildPlayerView, coverAt, createContext, createWorld, dropPickup, getEntity, inRelaySight, mergeBalance, refreshDerived, step, teamSees } from "@cyberlane/sim";
import { FogField, relayArea } from "../src/game/fog.ts";
import { Nav } from "../src/game/nav.ts";

const content = loadContent("district", "4v4");

function setup(): { ctx: MatchContext; world: World } {
  // Both objectives in play from the first second; waves late, so that only the placed units see.
  const balance = mergeBalance(content.balance, { objectives: { relay: { firstSeconds: 1 }, wrecker: { firstSpawnSeconds: 1 } }, drones: { firstWaveSeconds: 100000 } });
  const ctx = createContext(content.map, balance, content.mode, content.pricing);
  const world = createWorld(ctx, 5);
  return { ctx, world };
}

function op(world: World, seat: number): Entity {
  return getEntity(world, world.players[seat].entityId) as Entity;
}

function place(ctx: MatchContext, world: World, e: Entity, x: number, y: number): void {
  e.x = x;
  e.y = y;
  e.prevX = x;
  e.prevY = y;
  e.path = [];
  e.pathIdx = 0;
  refreshDerived(ctx, world);
}

function run(ctx: MatchContext, world: World, ticks: number): void {
  for (let i = 0; i < ticks; i++) step(ctx, world);
}

/** Every open cell: the client's field against what the core says about a body of the other team standing there. */
function compare(ctx: MatchContext, world: World, seat: number, label: string): { seen: number; cells: number; mismatches: string[]; fog: FogField } {
  const nav = new Nav(ctx.map, ctx.balance, world.players[seat].team === 0 ? "A" : "B");
  const fog = new FogField(nav, ctx.map.width, ctx.map.height, relayArea(ctx.map, ctx.balance.objectives.relay?.visionTags, ctx.rules.relay.on));
  const view = buildPlayerView(ctx, world, seat);
  fog.compute(view);
  fog.ease(0, true);
  const team = world.players[seat].team;
  const self = op(world, seat);
  const mismatches: string[] = [];
  let cells = 0;
  let seen = 0;
  for (let j = 0; j < fog.rows; j++) {
    for (let i = 0; i < fog.cols; i++) {
      const x = i + 0.5;
      const y = j + 0.5;
      if (!nav.isOpen(x, y)) continue;
      const probe = { ...self, x, y, kind: "operative", team: 1 - team, coverId: coverAt(ctx.grid, x, y), revealed: 0 } as Entity;
      // updateVision: the Relay shows its holder what stands in its area and is not hidden in cover.
      const relay = world.relay.owner === team && probe.coverId === -1 && inRelaySight(ctx, x, y);
      const core = relay || teamSees(ctx, world, team, probe, ctx.visionReach);
      const client = fog.value[j * fog.cols + i] === 1;
      if (client !== core && mismatches.length < 5) mismatches.push(`${label}: cell (${x}, ${y}) client ${client} core ${core}`);
      cells++;
      if (core) seen++;
    }
  }
  return { seen, cells, mismatches, fog };
}

test("the fog texture settles and fades again when the view changes", () => {
  const { ctx, world } = setup();
  const fog = new FogField(new Nav(ctx.map, ctx.balance, "A"), ctx.map.width, ctx.map.height);
  const view = buildPlayerView(ctx, world, 0);
  fog.compute(view);
  fog.ease(0, true);
  assert.ok(fog.bytes.includes(200), "the view includes a partially lit wall");
  fog.dirty = false;
  fog.compute(view);
  fog.ease(1 / 60);
  assert.equal(fog.dirty, false);
  fog.compute({ ...view, entities: [], structures: [] });
  fog.ease(1 / 60);
  assert.equal(fog.dirty, true);
  assert.ok(fog.bytes.some(b => b > 0 && b < 200));
  for (let i = 0; i < 90; i++) fog.ease(1 / 60);
  assert.ok(fog.bytes.every(b => b === 0));
});

test("fog: an own Sensor of ESCORT is a vision source that sees into cover, as the core's vision does", () => {
  const { ctx, world } = setup();
  run(ctx, world, 30);
  const a = op(world, 0);
  // The holder stands next to the cover patch in the middle of the trench (120, 75), outside it.
  place(ctx, world, a, 120, 69);
  dropPickup(ctx, world, "ESCORT", a.x, a.y, 0, -1);
  run(ctx, world, 2);
  assert.deepEqual(world.players[0].buffs.map((b) => b.name), ["ESCORT"], "the holder took the buff");
  run(ctx, world, 30 * 2);
  const view = buildPlayerView(ctx, world, 0);
  const sensors = view.entities.filter((e) => e.kind === "sensor");
  assert.equal(sensors.length, 2, "two Sensors in the view");
  assert.ok(sensors.every((s) => s.detects && s.vision > 0), "own Sensors are vision sources that detect");
  const r = compare(ctx, world, 0, "ESCORT");
  assert.deepEqual(r.mismatches, []);
  // Cover cells in the patch are seen through the Sensors (the holder stands outside the patch).
  const patch = ctx.map.cover[18];
  let coverSeen = 0;
  for (let y = Math.ceil(patch.y - patch.h / 2); y < patch.y + patch.h / 2; y++) {
    for (let x = Math.ceil(patch.x - patch.w / 2); x < patch.x + patch.w / 2; x++) {
      if (coverAt(ctx.grid, x + 0.5, y + 0.5) === 18 && r.fog.value[y * r.fog.cols + x] === 1) coverSeen++;
    }
  }
  assert.ok(coverSeen > 0, `cells of the cover patch seen through the Sensors: ${coverSeen}`);
  // Without the buff the same place leaves the patch dark (the holder alone does not see into cover).
  const plain = setup();
  run(plain.ctx, plain.world, 30);
  place(plain.ctx, plain.world, op(plain.world, 0), 120, 69);
  run(plain.ctx, plain.world, 30 * 2);
  const p = compare(plain.ctx, plain.world, 0, "no ESCORT");
  assert.deepEqual(p.mismatches, []);
  let plainCover = 0;
  for (let y = Math.ceil(patch.y - patch.h / 2); y < patch.y + patch.h / 2; y++) {
    for (let x = Math.ceil(patch.x - patch.w / 2); x < patch.x + patch.w / 2; x++) {
      if (coverAt(plain.ctx.grid, x + 0.5, y + 0.5) === 18 && p.fog.value[y * p.fog.cols + x] === 1) plainCover++;
    }
  }
  assert.equal(plainCover, 0, "without Sensors nothing of the patch is seen");
});

test("fog: the Relay's holder sees its trench and pits without a line of sight, except in cover; the other team does not", () => {
  const { ctx, world } = setup();
  run(ctx, world, 31);
  const a = op(world, 0);
  place(ctx, world, a, 120, 47);
  run(ctx, world, ctx.rules.relay.captureTicks + 2);
  assert.equal(world.relay.owner, 0, "team A holds the Relay");
  // The holder walks home: from now on only the Relay shows the trench.
  place(ctx, world, a, 15, 75);
  run(ctx, world, 3);
  const holder = compare(ctx, world, 0, "holder");
  assert.deepEqual(holder.mismatches, []);
  assert.ok(holder.fog.relayOpen, "the client knows its team holds the Relay");
  const at = (x: number, y: number): number => holder.fog.value[Math.floor(y) * holder.fog.cols + Math.floor(x)];
  assert.equal(at(120.5, 60.5), 1, "the trench between the pits is open to the holder");
  assert.equal(at(120.5, 103.5), 1, "the Wrecker's pit is open to the holder");
  assert.equal(at(120.5, 75.5), 0, "the cover patch in the trench stays closed");
  const other = compare(ctx, world, 4, "other team");
  assert.deepEqual(other.mismatches, []);
  assert.equal(other.fog.relayOpen, false);
  assert.equal(other.fog.value[60 * other.fog.cols + 120], 0, "the other team does not see the trench");
});
