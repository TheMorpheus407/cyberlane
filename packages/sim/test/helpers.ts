// Shared test fixtures: the real content files, a small hand-made map for staged situations, and helpers to
// place units and to run windows.
import { readFileSync } from "node:fs";
import { dirname, join } from "node:path";
import { fileURLToPath } from "node:url";
import type { BalanceData, Command, Entity, MapData, MatchContext, ModeData, World } from "../src/index.ts";
import { applyDamage, buildPlayerView, createContext, createWorld, getEntity, mergeBalance, refreshDerived, step, submitCommand } from "../src/index.ts";
import type { DamageType, PlayerView, SourceKind } from "../src/index.ts";

const CONTENT = join(dirname(fileURLToPath(import.meta.url)), "..", "..", "..", "content");

function readJson<T>(...parts: string[]): T {
  return JSON.parse(readFileSync(join(CONTENT, ...parts), "utf8")) as T;
}

export function loadBalance(): BalanceData {
  return readJson<BalanceData>("balance.json");
}

export function loadMap(id: string): MapData {
  return readJson<MapData>("maps", `${id}.json`);
}

export function loadModes(): Record<string, ModeData> {
  return readJson<Record<string, ModeData>>("modes.json");
}

/**
 * A small test map, 80 m by 40 m. One lane along y = 20 (12 m wide) between two bases, an alley above it
 * (y = 6) that is joined to the lane at x = 34 and x = 46 and separated from it by a wall in between, a cover
 * patch at (40, 24) and one camp of strays at (40, 6). Structures per team: Core, Gate, outer Node.
 */
export function tinyMap(): MapData {
  return {
    id: "tiny",
    name: "Tiny",
    layout: "test",
    metresPerPixel: 0.1,
    width: 80,
    height: 40,
    walkable: [
      { shape: "capsule", tag: "lane", ax: 10, ay: 20, bx: 70, by: 20, r: 6 },
      { shape: "disc", tag: "base", x: 10, y: 20, r: 8 },
      { shape: "disc", tag: "base", x: 70, y: 20, r: 8 },
      { shape: "capsule", tag: "alley", ax: 34, ay: 6, bx: 46, by: 6, r: 2.5 },
      { shape: "capsule", tag: "alley", ax: 34, ay: 6, bx: 34, by: 16, r: 2.5 },
      { shape: "capsule", tag: "alley", ax: 46, ay: 6, bx: 46, by: 16, r: 2.5 },
    ],
    bases: [
      { team: "A", x: 10, y: 20, r: 8, spawns: [{ x: 6, y: 18 }, { x: 6, y: 22 }] },
      { team: "B", x: 70, y: 20, r: 8, spawns: [{ x: 74, y: 18 }, { x: 74, y: 22 }] },
    ],
    lanes: [{ id: "mid", waypoints: [{ x: 14, y: 20 }, { x: 66, y: 20 }] }],
    structures: [
      { id: "A.core", team: "A", lane: null, kind: "core", x: 10, y: 20 },
      { id: "A.mid.gate", team: "A", lane: "mid", kind: "gate", x: 20, y: 20 },
      { id: "A.mid.outer", team: "A", lane: "mid", kind: "outer", x: 30, y: 20 },
      { id: "B.core", team: "B", lane: null, kind: "core", x: 70, y: 20 },
      { id: "B.mid.gate", team: "B", lane: "mid", kind: "gate", x: 60, y: 20 },
      { id: "B.mid.outer", team: "B", lane: "mid", kind: "outer", x: 50, y: 20 },
    ],
    camps: [{ id: "A.strays.1", type: "strays", side: "A", half: "top", buff: null, x: 40, y: 6 }],
    objectives: [],
    cover: [{ id: 0, x: 40, y: 24, w: 6, h: 3 }],
  };
}

export interface Scene {
  ctx: MatchContext;
  world: World;
}

export interface SceneOptions {
  map?: MapData;
  teamSize?: number;
  windowTicks?: number;
  /** Patch on top of balance.json. */
  balance?: Record<string, unknown>;
  /** Drone waves are off unless this is true, so that staged situations stay undisturbed. */
  waves?: boolean;
  /** Towers and Cores do not shoot unless this is true. */
  armedStructures?: boolean;
  /**
   * Operatives start without the innate Uplink unless this is true (content/balance.json, `innateUplink`): a
   * staged situation begins with the builds the test gives it, whatever the file ships.
   */
  uplink?: boolean;
  /** The sortie out of the base (content/balance.json, `base.sortie`) is off unless this is true, for the same reason. */
  sortie?: boolean;
  /**
   * Operatives without an order do nothing unless this is true (content/balance.json, `operative.guard`), for the
   * same reason: in a staged situation only what the test orders happens.
   */
  guard?: boolean;
}

export function scene(options: SceneOptions = {}): Scene {
  const map = options.map ?? tinyMap();
  // Staged effect fixtures change builds instantly. Sale-lock checks opt in with match balance.
  let balance = mergeBalance(loadBalance(), { credits: { usedProgramLockSeconds: 0 } });
  if (!options.waves) balance = mergeBalance(balance, { drones: { firstWaveSeconds: 1000000 } });
  if (balance.innateUplink !== undefined) balance = mergeBalance(balance, { innateUplink: { enabled: options.uplink === true } });
  if (balance.base.sortie !== undefined && options.sortie !== true) balance = mergeBalance(balance, { base: { sortie: { seconds: 0 } } });
  if (balance.operative.guard !== undefined && options.guard !== true) balance = mergeBalance(balance, { operative: { guard: { leash: 0 } } });
  if (options.balance) balance = mergeBalance(balance, options.balance);
  const mode: ModeData = {
    maps: [map.id],
    teamSize: options.teamSize ?? 2,
    windowTicks: options.windowTicks ?? 3,
    automation: "scripted",
  };
  const ctx = createContext(map, balance, mode);
  const world = createWorld(ctx, 1);
  if (!options.armedStructures) for (const s of world.structures) s.atkDamage = 0;
  return { ctx, world };
}

export function operative(s: Scene, seat: number): Entity {
  return getEntity(s.world, s.world.players[seat].entityId) as Entity;
}

export function structure(s: Scene, mapId: string): Entity {
  const i = s.ctx.map.structures.findIndex((d) => d.id === mapId);
  if (i < 0) throw new Error("no structure " + mapId);
  return s.world.structures[i];
}

/** Puts an entity at a position, standing still, and refreshes vision. */
export function place(s: Scene, e: Entity, x: number, y: number): void {
  e.x = x;
  e.y = y;
  e.prevX = x;
  e.prevY = y;
  e.path = [];
  e.pathIdx = 0;
  refreshDerived(s.ctx, s.world);
}

/** Parks every Operative far apart in its own base unless a test places it elsewhere. */
export function run(s: Scene, ticks: number): void {
  for (let i = 0; i < ticks; i++) step(s.ctx, s.world);
}

/** Submits a command and returns whether it was accepted into the buffer. */
export function send(s: Scene, seat: number, cmd: Command): boolean {
  return submitCommand(s.ctx, s.world, seat, cmd) !== null;
}

/** Runs until the next window boundary has been passed, so that buffered commands have been applied. */
export function runUntilApplied(s: Scene): void {
  for (let i = 0; i < 4 * s.ctx.windowTicks && s.world.commandBuffer.length > 0; i++) step(s.ctx, s.world);
  if (s.world.commandBuffer.length > 0) throw new Error("commands were not applied");
}

export function seconds(s: Scene, n: number): number {
  return Math.round(n * s.ctx.rules.tickRate);
}

// Deals damage to an entity as if `attacker` had hit it; the death, if any, is resolved by the next step.
export function hit(s: Scene, target: Entity, amount: number, attacker: Entity, type: DamageType = "override", sourceKind?: SourceKind): void {
  applyDamage(s.ctx, s.world, target, {
    targetId: target.id,
    amount,
    type,
    sourceKind: sourceKind ?? (attacker.kind === "operative" ? "basicAttack" : attacker.kind === "drone" ? "drone" : "structure"),
    attackerId: attacker.id,
    attackerTeam: attacker.team,
    attackerSeat: attacker.seat,
    programId: null,
    tick: s.world.tick,
  });
}

export function view(s: Scene, seat: number): PlayerView {
  return buildPlayerView(s.ctx, s.world, seat);
}

// Handle under which `e` appears in the views of the team of `seat`; 0 if that team has never seen it.
export function aliasFor(s: Scene, seat: number, e: Entity): number {
  return e.alias[s.world.players[seat].team];
}

// Sends an attack command from `seat` against `target` and runs until it has been applied.
export function orderAttack(s: Scene, seat: number, target: Entity, allowOwn = false): void {
  const cmd: Command = allowOwn
    ? { type: "attack", target: aliasFor(s, seat, target), allowOwn: true }
    : { type: "attack", target: aliasFor(s, seat, target) };
  if (!send(s, seat, cmd)) throw new Error("attack command was not accepted");
  runUntilApplied(s);
}

// Private events of a seat in the current window, by type.
export function privateEvents(s: Scene, seat: number, type: string): Record<string, unknown>[] {
  return s.world.seatEvents[seat].filter((e) => e.type === type) as unknown as Record<string, unknown>[];
}
