// Drones: waves on a schedule, target choice, and walking the lane route.
import type { DroneType } from "../content/data.ts";
import type { MatchContext } from "../context.ts";
import type { Entity, World } from "../types.ts";
import { CC_FORCED, CC_TAUNT } from "../types.ts";
import { forcedControl } from "../programs/status.ts";
import { addEntity, applyUnitRules, distSq, getEntity, inAttackRange } from "../world/entity.ts";
import { lineClear } from "../world/grid.ts";
import { queryRadius } from "../world/spatial.ts";
import { calledTarget, reachable } from "./droneAggro.ts";
import { emitPublic } from "./events.ts";
import { isMoving, resolveWalls, setGoal, steerTo, stopMoving } from "./movement.ts";
import { isAttackable, isEnemyTarget } from "./targeting.ts";

/** Ticks between two looks for a (better) target. */
const THINK_INTERVAL = 9;
/** A Drone gives up a target that gets this much further away than its acquisition range. */
const LEASH_EXTRA = 4;
/** Distance at which a route point counts as reached. */
const ARRIVE = 1.5;
const FORMATION_SPACING = 1.1;
const MAX_TARGET_RADIUS = 3;

// Lower is better. Decision: ordinary Drones fight Drones first, then structures, then Operatives, so that a wave
// that reaches a tower works on the tower instead of chasing players. Siege Drones put structures first.
function targetClass(d: Entity, t: Entity): number {
  if (t.kind === "structure") return d.prefersStructures ? 0 : 2;
  if (t.kind === "drone") return 1;
  return 3;
}

function acquire(ctx: MatchContext, world: World, d: Entity): Entity | undefined {
  const range = ctx.rules.drones.acquisition;
  const found = queryRadius(world.spatial, d.x, d.y, range + MAX_TARGET_RADIUS, world.queryScratch);
  let best: Entity | undefined;
  let bestClass = 0;
  let bestD = 0;
  for (let i = 0; i < found.length; i++) {
    const t = found[i];
    if (!isEnemyTarget(d, t)) continue;
    const reach = range + t.radius;
    const d2 = distSq(d, t);
    if (d2 > reach * reach) continue;
    const cls = targetClass(d, t);
    if (!best || cls < bestClass || (cls === bestClass && (d2 < bestD || (d2 === bestD && t.id < best.id)))) {
      if (!reachable(ctx, d, t)) continue;
      best = t;
      bestClass = cls;
      bestD = d2;
    }
  }
  return best;
}

/**
 * The route point a Drone at (x, y) heads for: the end of the route leg nearest to it, among the leg it is on
 * (the one ending at `from`) and all later ones. Never a point before `from`; of two legs equally near, the
 * earlier.
 */
function legAhead(route: number[], from: number, x: number, y: number): number {
  const n = route.length / 2;
  let best = from;
  let bestD = -1;
  for (let i = Math.max(1, from); i < n; i++) {
    const ax = route[i * 2 - 2];
    const ay = route[i * 2 - 1];
    const sx = route[i * 2] - ax;
    const sy = route[i * 2 + 1] - ay;
    const len2 = sx * sx + sy * sy;
    let t = len2 > 0 ? ((x - ax) * sx + (y - ay) * sy) / len2 : 0;
    t = Math.max(0, Math.min(1, t));
    const px = ax + sx * t - x;
    const py = ay + sy * t - y;
    const d2 = px * px + py * py;
    if (bestD < 0 || d2 < bestD - 1e-9) {
      bestD = d2;
      best = i;
    }
  }
  return best;
}

function followRoute(ctx: MatchContext, world: World, d: Entity): void {
  const route = ctx.routes[d.team][d.lane];
  const n = route.length / 2;
  if (d.routeIdx >= n) {
    stopMoving(d);
    return;
  }
  let tx = route[d.routeIdx * 2];
  let ty = route[d.routeIdx * 2 + 1];
  let dx = tx - d.x;
  let dy = ty - d.y;
  if (dx * dx + dy * dy < ARRIVE * ARRIVE) {
    d.routeIdx++;
    if (d.routeIdx >= n) {
      stopMoving(d);
      return;
    }
    tx = route[d.routeIdx * 2];
    ty = route[d.routeIdx * 2 + 1];
  }
  if (isMoving(d) && d.goalX === tx && d.goalY === ty) {
    // On its way to the route point. A planned way round an obstacle is given up as soon as the point can be
    // walked at directly: the plan's own corner points are places several Drones may be sent to at once, and
    // two bodies that want the same spot stand there pushing each other.
    if (d.path.length === 2 || !lineClear(ctx.grid, ctx.grid.nav, d.x, d.y, tx, ty)) return;
  } else {
    // Coming back from a fight: the march goes on from where the Drone is. The point to head for is the end of
    // the route leg nearest to it, which lies ahead of it along the lane however far the fight took it to the
    // side; the points behind it are never walked back to.
    d.routeIdx = legAhead(route, d.routeIdx, d.x, d.y);
    tx = route[d.routeIdx * 2];
    ty = route[d.routeIdx * 2 + 1];
    dx = tx - d.x;
    dy = ty - d.y;
    if (dx * dx + dy * dy < ARRIVE * ARRIVE && d.routeIdx + 1 < n) {
      d.routeIdx++;
      tx = route[d.routeIdx * 2];
      ty = route[d.routeIdx * 2 + 1];
    }
  }
  if (lineClear(ctx.grid, ctx.grid.nav, d.x, d.y, tx, ty)) {
    steerTo(d, tx, ty);
  } else if (setGoal(ctx, world, d, tx, ty)) {
    // Keep the route point as the goal marker so that the check above recognises it.
    d.goalX = tx;
    d.goalY = ty;
  } else {
    steerTo(d, tx, ty);
  }
}

export function updateDrones(ctx: MatchContext, world: World): void {
  const leash = ctx.rules.drones.acquisition + LEASH_EXTRA;
  const list = world.entities;
  for (let i = 0; i < list.length; i++) {
    const d = list[i];
    if (d.kind !== "drone" || !d.alive || d.isSummon || d.lane < 0) continue;
    if ((d.cc & CC_FORCED) !== 0) {
      const fc = forcedControl(world, d);
      if (fc && fc.kind === "taunt" && (d.cc & CC_TAUNT) !== 0) {
        const src = getEntity(world, fc.sourceId);
        d.targetId = src && isAttackable(src) && src.team !== d.team ? src.id : 0;
      } else {
        d.targetId = 0;
      }
      stopMoving(d);
      continue;
    }
    let t = getEntity(world, d.targetId);
    if (t) {
      const reach = leash + t.radius;
      if (!isEnemyTarget(d, t) || distSq(d, t) > reach * reach || !reachable(ctx, d, t)) t = undefined;
    }
    // An enemy Operative that attacked an allied one near the Drone comes first while the call lasts.
    const called = calledTarget(ctx, world, d, leash);
    if (called) {
      t = called;
    } else if (world.tick >= d.thinkTick) {
      d.thinkTick = world.tick + THINK_INTERVAL;
      const best = acquire(ctx, world, d);
      if (best && (!t || targetClass(d, best) < targetClass(d, t))) t = best;
    }
    d.targetId = t ? t.id : 0;
    if (!t) {
      followRoute(ctx, world, d);
    } else if (inAttackRange(d, t)) {
      stopMoving(d);
    } else {
      steerTo(d, t.x, t.y);
    }
  }
}

function spawnDrone(ctx: MatchContext, world: World, team: 0 | 1, lane: number, type: DroneType, slot: number): Entity {
  const route = ctx.routes[team][lane];
  // Formation behind the route start, three abreast, facing down the lane.
  let ux = route[2] - route[0];
  let uy = route[3] - route[1];
  const len = Math.sqrt(ux * ux + uy * uy);
  ux /= len;
  uy /= len;
  const row = Math.floor(slot / 3);
  // Mirrored for team B, so that the Drone with a given slot stands at mirror-image positions for both teams.
  const col = ((slot % 3) - 1) * (team === 0 ? 1 : -1);
  const x = route[0] - ux * row * FORMATION_SPACING - uy * col * FORMATION_SPACING;
  const y = route[1] - uy * row * FORMATION_SPACING + ux * col * FORMATION_SPACING;
  return createDrone(ctx, world, team, lane, type, x, y);
}

// Creates one Drone of a lane at a position. Its strength follows the match time (optional growth).
export function createDrone(ctx: MatchContext, world: World, team: 0 | 1, lane: number, type: DroneType, x: number, y: number): Entity {
  const rules = ctx.rules.drones;
  const d = addEntity(world, "drone", type, team, x, y);
  applyUnitRules(d, rules.types[type]);
  if (rules.growthPerMinute > 0) {
    const minutes = world.tick / (60 * ctx.rules.tickRate);
    const factor = 1 + rules.growthPerMinute * minutes;
    d.maxHp *= factor;
    d.hp = d.maxHp;
    d.atkDamage *= factor;
    d.baseAtkDamage = d.atkDamage;
  }
  d.lane = lane;
  d.routeIdx = 1;
  d.prefersStructures = rules.types[type].prefersStructures;
  d.reward = rules.types[type].reward;
  d.thinkTick = world.tick + (d.id % THINK_INTERVAL);
  resolveWalls(ctx.grid, d);
  d.prevX = d.x;
  d.prevY = d.y;
  return d;
}

/** Length of a route (a flat list of x, y pairs). */
function routeLength(route: number[]): number {
  let total = 0;
  for (let i = 2; i < route.length; i += 2) {
    const dx = route[i] - route[i - 2];
    const dy = route[i + 1] - route[i - 1];
    total += Math.sqrt(dx * dx + dy * dy);
  }
  return total;
}

/** How far along a route a point is: the arc length of the point of the route nearest to it. */
export function routeProgress(route: number[], x: number, y: number): number {
  let best = 0;
  let bestD = -1;
  let before = 0;
  for (let i = 2; i < route.length; i += 2) {
    const ax = route[i - 2];
    const ay = route[i - 1];
    const dx = route[i] - ax;
    const dy = route[i + 1] - ay;
    const len2 = dx * dx + dy * dy;
    const len = Math.sqrt(len2);
    let t = len2 > 0 ? ((x - ax) * dx + (y - ay) * dy) / len2 : 0;
    t = Math.max(0, Math.min(1, t));
    const px = ax + dx * t - x;
    const py = ay + dy * t - y;
    const d2 = px * px + py * py;
    if (bestD < 0 || d2 < bestD) {
      bestD = d2;
      best = before + len * t;
    }
    before += len;
  }
  return best;
}

/**
 * Wave rule `reinforceFrontShare`: true if the team's next wave on the lane is reinforced, because an enemy
 * Drone of that lane has come further down the lane than the given share of its length (0.5 is the middle).
 * Read when the wave is created, from positions everybody can see.
 */
export function reinforced(ctx: MatchContext, world: World, team: 0 | 1, lane: number): boolean {
  const share = ctx.rules.waves.reinforceFrontShare;
  if (share <= 0 || ctx.rules.reinforce.length === 0) return false;
  const route = ctx.routes[1 - team][lane];
  const limit = share * routeLength(route);
  for (const e of world.entities) {
    if (e.kind !== "drone" || !e.alive || e.team === team || e.lane !== lane) continue;
    if (routeProgress(route, e.x, e.y) > limit) return true;
  }
  return false;
}

/** Number of siege Drones in a team's wave: one every n-th wave, plus reinforcement while the enemy Gate is down. */
export function siegeCount(ctx: MatchContext, world: World, team: 0 | 1, lane: number, waveNumber: number): number {
  const rules = ctx.rules;
  let count = rules.drones.siegeEvery > 0 && waveNumber % rules.drones.siegeEvery === 0 ? 1 : 0;
  for (const s of world.structures) {
    if (s.subtype === "gate" && s.team !== team && s.lane === lane && !s.alive) count += rules.gate.reinforcementSiege;
  }
  return count;
}

export function spawnWaves(ctx: MatchContext, world: World): void {
  const rules = ctx.rules.drones;
  if (world.tick < rules.firstWave || (world.tick - rules.firstWave) % rules.waveInterval !== 0) return;
  for (let lane = 0; lane < world.lanes.length; lane++) {
    const waveNumber = ++world.lanes[lane].wavesSpawned;
    // The team whose Drones are created first gets the lower ids, and ids break ties (nearest target, same
    // distance). The order therefore alternates by wave and lane, so that neither team keeps that edge.
    const first = (waveNumber + lane) % 2 === 0 ? 0 : 1;
    // Both answers are read before either wave exists, so that the order of creation does not matter.
    const extra = [reinforced(ctx, world, 0, lane), reinforced(ctx, world, 1, lane)];
    for (const team of [first, 1 - first] as (0 | 1)[]) {
      let slot = 0;
      for (const part of rules.wave) {
        for (let k = 0; k < part.count; k++) spawnDrone(ctx, world, team, lane, part.type, slot++);
      }
      const siege = siegeCount(ctx, world, team, lane, waveNumber);
      for (let k = 0; k < siege; k++) spawnDrone(ctx, world, team, lane, "siege", slot++);
      if (extra[team]) {
        for (const part of ctx.rules.reinforce) {
          for (let k = 0; k < part.count; k++) spawnDrone(ctx, world, team, lane, part.type, slot++);
        }
      }
    }
    world.events.push({ type: "wave", tick: world.tick, lane, wave: waveNumber });
  }
  emitPublic(world, { type: "wave", tick: world.tick, wave: world.lanes[0].wavesSpawned });
}
