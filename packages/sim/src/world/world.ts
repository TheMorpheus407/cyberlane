// Initial world state for a match.
import type { MatchContext } from "../context.ts";
import { TIER, teamIndex } from "../context.ts";
import type { Player, World } from "../types.ts";
import { TEAM_NEUTRAL, WINNER_NONE } from "../types.ts";
import { addEntity, applyUnitRules } from "./entity.ts";
import { createPathScratch } from "./pathfind.ts";
import { createSpatialIndex, rebuildSpatialIndex } from "./spatial.ts";
import { equipPrograms } from "../programs/runtime.ts";
import { updateStructureState } from "../systems/structures.ts";
import { innatePrograms } from "../systems/transaction.ts";
import { updateVision } from "../systems/vision.ts";

/** Offsets of camp members around the camp centre, by member count. */
const CAMP_OFFSETS: number[][] = [
  [],
  [0, 0],
  [-1.2, 0, 1.2, 0],
  [-1.2, 0.8, 1.2, 0.8, 0, -1],
  [-1.2, 0.9, 1.2, 0.9, -1.2, -0.9, 1.2, -0.9],
];

export function createWorld(ctx: MatchContext, seed: number): World {
  const world: World = {
    tick: 0,
    seed: seed >>> 0,
    nextId: 1,
    entities: [],
    byId: new Map(),
    structures: [],
    players: [],
    teams: [
      { nextAlias: 1, entityOfAlias: new Map() },
      { nextAlias: 1, entityOfAlias: new Map() },
    ],
    lanes: ctx.laneIds.map(() => ({ wavesSpawned: 0 })),
    camps: [],
    relay: { entityId: 0, owner: -1, lockedUntil: 0, capTeam: -1, capTicks: 0 },
    wrecker: { entityId: 0, respawnTick: -1, takenBy: -1, lane: -1, joinTick: -1, hitAt: new Array<number>(ctx.seats).fill(-1), retargetTick: 0 },
    winner: WINNER_NONE,
    endTick: -1,
    commandBuffer: [],
    damageQueue: [],
    dying: [],
    nextExecId: 1,
    nextStatusId: 1,
    fxQueue: [],
    fxDelayed: [],
    fxSeq: 0,
    statuses: [],
    statusDirty: [],
    events: [],
    teamEvents: [[], []],
    seatEvents: [],
    spatial: createSpatialIndex(ctx.map.width, ctx.map.height),
    pathScratch: createPathScratch(ctx.grid),
    queryScratch: [],
    barriers: [],
    tempWalls: [],
    smokes: [],
    brushes: [],
    seatFxQueued: new Array<number>(ctx.seats).fill(0),
  };
  const rules = ctx.rules;

  // Structures first, in map order, so that their ids are the same in every match on this map.
  for (const s of ctx.map.structures) {
    const e = addEntity(world, "structure", s.kind, teamIndex(s.team), s.x, s.y, true);
    applyUnitRules(e, rules.structures[s.kind]);
    e.tier = TIER[s.kind];
    e.lane = s.lane === null ? -1 : ctx.laneIds.indexOf(s.lane);
    world.structures.push(e);
  }

  for (let seat = 0; seat < ctx.seats; seat++) {
    const team = seat < ctx.teamSize ? 0 : 1;
    const slot = seat % ctx.teamSize;
    const spawn = ctx.bases[team].spawns[slot];
    const e = addEntity(world, "operative", "operative", team, spawn.x, spawn.y, true);
    applyUnitRules(e, rules.operative);
    e.seat = seat;
    e.baseCompute = rules.operativeCompute;
    e.compute = rules.operativeCompute;
    e.bwMax = rules.bandwidth.max;
    e.bw = e.bwMax;
    e.bwRegen = rules.bandwidth.regen;
    e.enMax = rules.energy.max;
    e.en = e.enMax;
    e.enRegen = rules.energy.regen;
    const augments: Record<string, number> = {};
    for (const id of rules.augmentIds) augments[id] = 0;
    const player: Player = {
      seat,
      team,
      slot,
      entityId: e.id,
      credits: rules.credits.start,
      earned: rules.credits.start,
      spent: 0,
      build: { augments, programs: [] },
      kills: 0,
      deaths: 0,
      assists: 0,
      lastHits: 0,
      denies: 0,
      campKills: 0,
      relayCredits: 0,
      damagedAt: new Array<number>(ctx.seats).fill(-1),
      nextSeq: 0,
      programs: [],
      revision: 0,
      price: 0,
      casting: null,
      channel: null,
      usedLocks: [],
      lastSeenCast: [undefined, undefined],
      rosterAlias: [e.alias[0], e.alias[1]],
      dmgRchHist: [],
      buffs: [],
      granted: [],
    };
    world.players.push(player);
    world.seatEvents.push([]);
  }

  // Camp members exist from the start and wait, dead, for the first spawn.
  for (let i = 0; i < ctx.map.camps.length; i++) {
    const camp = ctx.map.camps[i];
    const type = rules.camps.types[camp.type];
    if (!type) throw new Error(`balance has no camp type ${camp.type}`);
    const offsets = CAMP_OFFSETS[Math.min(type.count, CAMP_OFFSETS.length - 1)];
    const members: number[] = [];
    for (let m = 0; m < type.count; m++) {
      // Mirrored on the right half of the map, so that both halves are exact mirror images member by member.
      const ox = offsets[(m * 2) % offsets.length] * (camp.x > ctx.map.width / 2 ? -1 : 1);
      const oy = offsets[(m * 2 + 1) % offsets.length];
      const e = addEntity(world, "neutral", camp.type, TEAM_NEUTRAL, camp.x + ox, camp.y + oy, true);
      applyUnitRules(e, type);
      e.campId = i;
      e.reward = type.credits;
      e.alive = false;
      e.hp = 0;
      members.push(e.id);
    }
    world.camps.push({ def: i, members, respawnTick: rules.camps.firstSpawn });
  }

  // Relay and Wrecker (M5, systems/objectives.ts). The Relay is a mast that is held, never fought: it stays
  // inert. The Wrecker waits, dead, for its first spawn like a camp. Switched off in the data, either one stands
  // on the map as an inert entity without rules.
  for (const o of ctx.map.objectives) {
    const e = addEntity(world, "neutral", o.type, TEAM_NEUTRAL, o.x, o.y, true);
    e.radius = 1.5;
    e.maxHp = 1;
    e.hp = 1;
    e.inert = true;
    if (o.type === "relay" && world.relay.entityId === 0) {
      e.radius = ctx.balance.objectives.relay.radius;
      world.relay.entityId = e.id;
    } else if (o.type === "wrecker" && world.wrecker.entityId === 0) {
      applyUnitRules(e, rules.wrecker.neutral);
      world.wrecker.entityId = e.id;
      if (rules.wrecker.on) {
        e.inert = false;
        e.alive = false;
        e.hp = 0;
        world.wrecker.respawnTick = rules.wrecker.firstSpawn;
      }
    }
  }

  // What every Operative holds without a purchase (the Uplink, if its switch is on) is there from the first tick,
  // without a charge, like a Program that was just bought. It is held, not bought: the build stays empty.
  const innate = innatePrograms(ctx.rules);
  if (innate.length > 0) {
    for (const player of world.players) equipPrograms({ ctx, world }, player, innate);
  }

  // Everything created so far is public knowledge (the map and the roster): both teams have handles for it.

  updateStructureState(ctx, world);
  rebuildSpatialIndex(world.spatial, world.entities);
  updateVision(ctx, world);
  return world;
}
