import assert from "node:assert/strict";
import { test } from "node:test";
import { laneLine, progressOf } from "@cyberlane/botclient";
import { BOT_STYLES } from "@cyberlane/protocol";
import type { Entity } from "@cyberlane/sim";
import { attackBlockReason, createContext, createWorld, getEntity, hashWorld, inAttackRange, inOwnBase, ORDER_ATTACK, ORDER_NONE, resubmitEnvelope, step, teamName } from "@cyberlane/sim";
import { distanceToLane } from "../../botclient/src/geometry.ts";
import type { LaneLine } from "../../botclient/src/geometry.ts";
import { loadContent } from "../src/content.ts";
import { SCRIPT_BOTS, scriptType } from "../src/scriptLeague.ts";
import { haltLines, runScriptMatch } from "../src/scripts.ts";
import type { DistrictMatch } from "./district-room.mjs";
import { startDistrictRoom } from "./district-room.mjs";

const LANE_RADIUS = 6.2; // District's lane corridors.
const traceStyle = process.env.CYBERLANE_OPENING_TRACE;

type OpeningWorld = Pick<DistrictMatch, "ctx" | "world">;

function stationaryReason(match: OpeningWorld, e: Entity, line: LaneLine, laneIndex: number): string | null {
  const target = e.order === ORDER_ATTACK ? getEntity(match.world, e.targetId) : undefined;
  if (target && attackBlockReason(e, target, e.allowOwn) === null && inAttackRange(e, target)) return "attacking in range";
  if (e.cc !== 0 || e.busyUntil > match.world.tick) return "crowd control or casting";
  if (inOwnBase(match.ctx, e)) return e.hp < e.maxHp * 0.9 ? "healing in base" : null;
  // A hold can be within moveTo's stop tolerance even if the last move had a different goal.
  if (e.order !== ORDER_NONE || distanceToLane(line, e.x, e.y) > LANE_RADIUS ||
      match.world.entities.some((t) => inAttackRange(e, t) && attackBlockReason(e, t, false) === null)) return null;
  if (Math.hypot(e.x - e.goalX, e.y - e.goalY) < 0.7) return "holding a reached lane position";
  if (match.world.structures.some((t) => t.alive && t.team !== e.team && t.lane === laneIndex &&
      Math.hypot(t.x - e.x, t.y - e.y) <= t.atkRange + 3)) return "holding outside enemy tower fire";
  const here = progressOf(line, e.x, e.y);
  const wave = match.world.entities.filter((d) => d.kind === "drone" && d.alive && d.team === e.team && d.lane === laneIndex);
  if (wave.length > 0 && wave.every((d) => progressOf(line, d.x, d.y) - here <= 5)) return "waiting for allied Drones to advance";
  return null;
}

function watchOpening(
  match: OpeningWorld,
  lineup: { seat: number; label: string; lane: string; jungle: boolean }[],
  exits: Map<number, number>,
  errors: string[],
) {
  const { ctx, world } = match;
  const hz = ctx.rules.tickRate;
  const bots = lineup.map(({ seat, label, lane, jungle }) => {
    const p = world.players[seat];
    const entity = getEntity(world, p.entityId);
    assert.ok(entity?.alive && inOwnBase(ctx, entity), `seat ${seat} starts in base`);
    const team = teamName(p.team);
    return {
      seat, label, entity, line: laneLine(ctx.map, lane, team),
      laneIndex: ctx.map.lanes.findIndex((l) => l.id === lane),
      camps: jungle ? ctx.map.camps.filter((c) => c.side === team) : [],
      arrivedAt: Infinity, lastActive: { x: entity.x, y: entity.y, tick: 0 }, reported: false,
    };
  });
  return {
    sample() {
      const tick = world.tick;
      for (const b of bots) {
        const e = b.entity;
        if (e.alive && !inOwnBase(ctx, e)) {
          if (!exits.has(b.seat)) exits.set(b.seat, tick / hz);
          if (b.arrivedAt === Infinity && (distanceToLane(b.line, e.x, e.y) <= LANE_RADIUS ||
              b.camps.some((c) => Math.hypot(e.x - c.x, e.y - c.y) <= e.atkRange + 6))) b.arrivedAt = tick / hz;
        }
        const last = b.lastActive;
        if (!e.alive || Math.hypot(e.x - last.x, e.y - last.y) >= 0.5 || stationaryReason(match, e, b.line, b.laneIndex)) {
          b.lastActive = { x: e.x, y: e.y, tick };
        } else if (tick - last.tick > 10 * hz && !b.reported) {
          b.reported = true;
          errors.push(`${b.label} still from ${last.tick / hz}s at (${e.x.toFixed(2)}, ${e.y.toFixed(2)}) (order ${e.order}, goal ${e.goalX}, ${e.goalY})`);
        }
      }
    },
    check(traceScenario?: string) {
      for (const b of bots) {
        const exit = exits.get(b.seat);
        if (traceScenario) console.log(JSON.stringify({
          scenario: traceScenario, bot: b.label, firstExitSeconds: exit ?? null, arrivalSeconds: Number.isFinite(b.arrivedAt) ? b.arrivedAt : null,
        }));
        if (exit === undefined || exit > 15) errors.push(`${b.label} first exit: ${exit === undefined ? "never" : `${exit}s`}`);
        if (b.arrivedAt > 45) errors.push(`${b.label} did not reach its lane or jungle within 45s`);
      }
      assert.equal(world.tick, 180 * hz, "played all three minutes");
      assert.deepEqual(errors, []);
    },
  };
}

function traceWindow(match: DistrictMatch, scenario: string, exits: Map<number, number>): void {
  for (const p of match.world.players) {
    const plan = match.seats[p.seat];
    if (plan.kind !== "bot" || exits.has(p.seat)) continue;
    const e = getEntity(match.world, p.entityId);
    if (!e?.alive || !inOwnBase(match.ctx, e)) continue;
    const commands = match.world.commandBuffer
      .filter((c) => c.seat === p.seat && c.window === match.window)
      .map(({ cmd }) => cmd.type === "commit" ? { type: cmd.type, programs: cmd.build.programs?.map((p) => p.id) } : cmd);
    console.log(JSON.stringify({
      scenario, seat: p.seat, ...plan, tick: match.world.tick, x: e.x, y: e.y, order: e.order,
      goal: [e.goalX, e.goalY], nextPathPoint: e.path.slice(e.pathIdx, e.pathIdx + 2), commands,
    }));
  }
}

// All lobby positions for one human, plus multiple seeds with and without input in the host's default seat.
const scenarios = [
  ...Array.from({ length: 8 }, (_, humanSeat) => ({ humanSeat, seed: 1, active: humanSeat % 2 !== 0 })),
  ...[1, 7, 19].flatMap((seed) => [false, true]
    .filter((active) => seed !== 1 || active)
    .map((active) => ({ humanSeat: 0, seed, active }))),
];

for (const style of BOT_STYLES) {
  for (const { seed, humanSeat, active } of scenarios) {
    const scenario = `${style}, seed ${seed}, human seat ${humanSeat} ${active ? "playing" : "idle"}`;
    test(`District 4v4 opening: ${scenario}`, () => {
      const exits = new Map<number, number>();
      const errors: string[] = [];
      const match = startDistrictRoom({
        style, seed, humanSeat, active,
        onBoundary: traceStyle === style ? (m) => traceWindow(m, scenario, exits) : undefined,
        onError: (line) => errors.push(line),
      });
      try {
        const hz = match.ctx.rules.tickRate;
        const lineup = match.seats.flatMap((plan, seat) => {
          if (plan.kind !== "bot") return [];
          return [{ seat, label: `seat ${seat} ${plan.bot}/${plan.lane}`, lane: plan.lane, jungle: plan.bot === "jungler" }];
        });
        assert.equal(lineup.length, 7);
        const opening = watchOpening(match, lineup, exits, errors);
        const human = getEntity(match.world, match.world.players[humanSeat].entityId);
        assert.ok(human);
        let humanLeft = false;
        for (let i = 0; i < 180 * hz && match.running; i++) {
          match.advance(1);
          if (human.alive && !inOwnBase(match.ctx, human)) humanLeft = true;
          opening.sample();
        }
        assert.equal(humanLeft, active, "human input took effect");
        opening.check(traceStyle === style ? scenario : undefined);
      } finally {
        match.stop();
      }
    });
  }
}

for (const [index, seed] of [1, 7, 19].entries()) {
  const scenario = `Lua, seed ${seed}`;
  test(`District 4v4 opening: ${scenario}`, async () => {
    const content = loadContent("district", "4v4");
    // Rotate the eight seats through all ten examples, with the mode's solo, duo and jungle assignments.
    const defaults = content.mode.defaultBots ?? [];
    const roster = [...defaults, ...defaults].map(({ type, lane }, seat) => ({
      type: scriptType(SCRIPT_BOTS[(defaults.length * index + seat) % SCRIPT_BOTS.length]),
      lane, role: type === "jungler" ? "jungle" : "lane",
    }));
    const { log, scripts } = await runScriptMatch(content, {
      seed, roster: roster.slice(0, defaults.length), rosterB: roster.slice(defaults.length), maxMinutes: 3,
    });
    assert.equal(scripts.length, 8);
    const ctx = createContext(content.map, content.balance, content.mode, content.pricing);
    const world = createWorld(ctx, seed);
    const lineup = roster.map(({ type, lane, role }, seat) => ({ seat, label: `seat ${seat} ${type}/${lane}`, lane, jungle: role === "jungle" }));
    const opening = watchOpening({ ctx, world }, lineup, new Map(), haltLines(scripts));
    // Replay the Lua commands to observe movement every simulation tick, including between command windows.
    for (const entry of log.windows) {
      for (const [seat, seq, cmd] of entry.c ?? []) resubmitEnvelope(ctx, world, { seat, seq, cmd, window: entry.w });
      for (let i = 0; i < ctx.windowTicks && world.tick < log.end.tick; i++) {
        step(ctx, world);
        opening.sample();
      }
    }
    assert.equal(hashWorld(world), log.end.h, "replay reached the recorded state");
    opening.check(traceStyle === "lua" ? scenario : undefined);
  });
}
