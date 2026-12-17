// The immutable side of a match: map, compiled rules, navigation grid and Drone routes. Built once per match.
import type { BalanceData, MapData, ModeData, PricingData, StructureKind, TeamName, WalkShape } from "./content/data.ts";
import { BLOCKS } from "./programs/registry.ts";
import type { CompiledProgram } from "./programs/types.ts";
import { compileProgram } from "./programs/validate.ts";
import type { PriceContext } from "./pricing/price.ts";
import { createPriceContext } from "./pricing/price.ts";
import defaultPricing from "../../../content/pricing.json" with { type: "json" };
import type { Rules } from "./content/rules.ts";
import { compileRules, mergeBalance } from "./content/rules.ts";
import { statLimit } from "./content/statLimits.ts";
import type { Grid } from "./world/grid.ts";
import { buildGrid, lineClear } from "./world/grid.ts";
import { createPathScratch, findPath } from "./world/pathfind.ts";

export const TIER: Record<StructureKind, number> = { outer: 0, middle: 1, gate: 2, core: 3 };

/** Distance from the edge of the enemy Core at which a Drone route ends. */
const ROUTE_END_GAP = 2.5;
// Largest distance between two consecutive points of a Drone route.
const ROUTE_SPACING = 4;

export interface BaseInfo {
  x: number;
  y: number;
  r: number;
  spawns: { x: number; y: number }[];
}

export interface MatchContext {
  map: MapData;
  // Balance in effect for this match: balance.json with the mode's overrides applied.
  balance: BalanceData;
  mode: ModeData;
  rules: Rules;
  grid: Grid;
  teamSize: number;
  seats: number;
  windowTicks: number;
  laneIds: string[];
  /** Bases by team index. */
  bases: [BaseInfo, BaseInfo];
  /** Drone routes as flat x, y polylines: routes[team][lane]. */
  routes: number[][][];
  /** Coefficients of the price function P(E), fixed for the match (v2 section 7, pricing contract). */
  pricing: PriceContext;
  /** The pricing data the coefficients came from, for clients and bots (it is public content). */
  pricingData: PricingData;
  // ---- Objectives (M5)
  /** The Programs each implemented buff grants its holder, compiled from `balance.buffs` with the rule blocks. */
  buffPrograms: Record<string, CompiledProgram[]>;
  /** The map's walkable shapes the holder of the Relay sees (shapes with one of the Relay's vision tags). */
  relayArea: WalkShape[];
  /** The largest vision radius any source can have: the reach of the vision search. */
  visionReach: number;
}

/** Compiles the Programs of the buffs. A definition the compiler refuses is an error in the content. */
function compileBuffs(balance: BalanceData): { programs: Record<string, CompiledProgram[]>; vision: number } {
  const programs: Record<string, CompiledProgram[]> = {};
  let vision = 0;
  for (const name of Object.keys(balance.buffs).sort()) {
    const buff = balance.buffs[name];
    if (!buff.implemented) continue;
    const list: CompiledProgram[] = [];
    for (const def of buff.programs) {
      const r = compileProgram(def, BLOCKS, balance.programs);
      if (r.program === null) throw new Error(`balance: buff ${name}: ${r.errors.join("; ")}`);
      for (const n of r.program.nodes) {
        if (n.block === "wld.sensor") vision = Math.max(vision, n.p.vision as number);
      }
      list.push(r.program);
    }
    programs[name] = list;
  }
  return { programs, vision };
}

/** content/pricing.json as shipped. A match uses it unless the caller hands in other pricing data. */
export const DEFAULT_PRICING: PricingData = defaultPricing;

export function teamIndex(name: TeamName): 0 | 1 {
  return name === "A" ? 0 : 1;
}

export function teamName(team: number): TeamName {
  return team === 0 ? "A" : "B";
}

function requireBase(map: MapData, name: TeamName): BaseInfo {
  const b = map.bases.find((x) => x.team === name);
  if (!b) throw new Error(`map ${map.id}: no base for team ${name}`);
  // The rules know a base by its home area (healing, shop, sortie); the plaza around it is the world's.
  const home = b.home ?? b;
  return { x: home.x, y: home.y, r: home.r, spawns: b.spawns.map((p) => ({ x: p.x, y: p.y })) };
}

export function createContext(map: MapData, baseBalance: BalanceData, mode: ModeData, pricing: PricingData = DEFAULT_PRICING): MatchContext {
  // The mode may patch the balance; everything downstream (rules, bots, views) uses the patched numbers.
  const balance = mergeBalance(baseBalance, mode.balanceOverrides);
  if (!mode.maps.includes(map.id)) throw new Error(`mode does not allow map ${map.id}`);
  if (mode.windowTicks < 1 || mode.teamSize < 1) throw new Error("mode: windowTicks and teamSize must be positive");
  const rules = compileRules(balance);
  const bases: [BaseInfo, BaseInfo] = [requireBase(map, "A"), requireBase(map, "B")];
  for (const b of bases) {
    if (b.spawns.length < mode.teamSize) throw new Error(`map ${map.id}: fewer spawn points than seats per team`);
  }
  const footprints = map.structures.map((s) => ({ x: s.x, y: s.y, r: rules.structures[s.kind].radius }));
  const grid = buildGrid(map, footprints);
  const laneIds = map.lanes.map((l) => l.id);
  if (laneIds.length === 0) throw new Error(`map ${map.id}: no lanes`);

  const scratch = createPathScratch(grid);
  const routes: number[][][] = [[], []];
  for (const team of [0, 1] as const) {
    const enemyCore = map.structures.find((s) => s.kind === "core" && teamIndex(s.team) !== team);
    if (!enemyCore) throw new Error(`map ${map.id}: missing Core`);
    for (const lane of map.lanes) {
      const way = lane.route ?? lane.waypoints;
      const pts = team === 0 ? way.slice() : way.slice().reverse();
      const last = pts[pts.length - 1];
      const dx = last.x - enemyCore.x;
      const dy = last.y - enemyCore.y;
      const d = Math.sqrt(dx * dx + dy * dy);
      const gap = rules.structures.core.radius + ROUTE_END_GAP;
      if (d > gap) pts.push({ x: enemyCore.x + (dx / d) * gap, y: enemyCore.y + (dy / d) * gap });
      const route: number[] = [pts[0].x, pts[0].y];
      for (let i = 1; i < pts.length; i++) {
        const fromX = route[route.length - 2];
        const fromY = route[route.length - 1];
        const leg = findPath(grid, scratch, fromX, fromY, pts[i].x, pts[i].y);
        if (!leg) throw new Error(`map ${map.id}: lane ${lane.id} is not walkable between waypoints ${i - 1} and ${i}`);
        for (const v of leg) route.push(v);
      }
      routes[team].push(route);
    }
  }
  // Route points every few metres: a Drone that comes back from a fight then has a point in plain sight ahead
  // and does not need a search to rejoin its route.
  for (const team of [0, 1]) routes[team] = routes[team].map(densify);
  // Both maps are mirrored left to right. If the mirror image of team A's route is walkable, team B uses it, so
  // that both teams' Drones walk routes of exactly the same shape and length. Otherwise B keeps its own search.
  for (let lane = 0; lane < routes[0].length; lane++) {
    const mirrored = mirrorRoute(grid, routes[0][lane]);
    if (mirrored && closeTo(mirrored, routes[1][lane])) routes[1][lane] = mirrored;
  }
  const buffs = compileBuffs(balance);
  const droneVision = Math.max(rules.drones.types.melee.vision, rules.drones.types.ranged.vision, rules.drones.types.siege.vision);
  let maxOperativeVision = rules.operative.vision;
  for (const id of rules.augmentIds) {
    const a = rules.augments[id];
    if (a.stat === "visionRange") maxOperativeVision = Math.max(maxOperativeVision, statLimit(rules, a.stat) ?? maxOperativeVision);
  }
  const sensorVisionParam = BLOCKS["wld.sensor"]?.params.vision;
  const maxSensorVision = sensorVisionParam && sensorVisionParam.kind === "number" ? sensorVisionParam.max : 30;
  return {
    buffPrograms: buffs.programs,
    relayArea: rules.relay.on ? map.walkable.filter((s) => rules.relay.visionTags.includes(s.tag)) : [],
    visionReach: Math.max(maxOperativeVision, maxSensorVision, rules.structures.outer.vision, droneVision, rules.wrecker.mech.vision, buffs.vision),
    map,
    balance,
    mode,
    rules,
    grid,
    teamSize: mode.teamSize,
    seats: mode.teamSize * 2,
    windowTicks: mode.windowTicks,
    laneIds,
    bases,
    routes,
    pricing: createPriceContext(rules, pricing, mode.windowTicks, mode.teamSize),
    pricingData: pricing,
  };
}

function mirrorRoute(grid: Grid, route: number[]): number[] | null {
  const out: number[] = [];
  for (let i = 0; i < route.length; i += 2) out.push(grid.width - route[i], route[i + 1]);
  for (let i = 2; i < out.length; i += 2) {
    if (!lineClear(grid, grid.free, out[i - 2], out[i - 1], out[i], out[i + 1])) return null;
  }
  return out;
}

// True if both routes start and end within a few metres of each other, i.e. they serve the same lane and team.
function closeTo(a: number[], b: number[]): boolean {
  const near = (i: number, j: number): boolean => Math.abs(a[i] - b[j]) < 4 && Math.abs(a[i + 1] - b[j + 1]) < 4;
  return near(0, 0) && near(a.length - 2, b.length - 2);
}

function densify(route: number[]): number[] {
  const out: number[] = [route[0], route[1]];
  for (let i = 2; i < route.length; i += 2) {
    const ax = route[i - 2];
    const ay = route[i - 1];
    const dx = route[i] - ax;
    const dy = route[i + 1] - ay;
    const parts = Math.max(1, Math.ceil(Math.sqrt(dx * dx + dy * dy) / ROUTE_SPACING));
    for (let k = 1; k <= parts; k++) out.push(ax + (dx * k) / parts, ay + (dy * k) / parts);
  }
  return out;
}
