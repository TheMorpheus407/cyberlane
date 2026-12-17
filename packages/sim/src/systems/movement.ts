// Movement: path following, separation of bodies, circle collision against walls, and a stuck guard.
import type { MatchContext } from "../context.ts";
import type { Entity, World } from "../types.ts";
import { CC_FORCED, CC_HARD, CC_ROOT, DISP_LEAP, DISP_NONE, PROT_STASIS } from "../types.ts";
import { stopsBody } from "../programs/interception.ts";
import { forcedControl } from "../programs/status.ts";
import { getEntity, inAttackRange } from "../world/entity.ts";
import type { Grid } from "../world/grid.ts";
import { lineClear, navMaskFor, nearestNavCell } from "../world/grid.ts";
import { findPath } from "../world/pathfind.ts";
import { bucketCol, bucketRow, rebuildSpatialIndex } from "../world/spatial.ts";
import { isAttackable } from "./targeting.ts";

/** Share of an overlap that is resolved per tick. Below 1 keeps crowds from jittering. */
const SEPARATION_STIFFNESS = 0.8;
/** Largest body radius, for neighbour queries. */
const MAX_RADIUS = 2;
/** Ticks without progress after which a unit plans its route again. */
const STUCK_TICKS = 15;
/** A new goal this close to the old one reuses the current route. */
const RETARGET_RADIUS = 3;

/** Plans a route to the point (A* with a straight-line shortcut). Returns false if there is none. */
export function setGoal(ctx: MatchContext, world: World, e: Entity, x: number, y: number): boolean {
  const g = ctx.grid;
  const gx = Math.max(0.5, Math.min(g.width - 0.5, x));
  const gy = Math.max(0.5, Math.min(g.height - 0.5, y));
  if (e.terrainPass) {
    steerTo(e, gx, gy);
    e.stuck = 0;
    return true;
  }
  if (retarget(g, e, gx, gy)) return true;
  const path = (e.team === 1 ? mirroredPath(g, world, e.x, e.y, gx, gy, e.radius) : null) ?? findPath(g, world.pathScratch, e.x, e.y, gx, gy, e.radius);
  if (!path) return false;
  e.path = path;
  e.pathIdx = 0;
  e.goalX = path[path.length - 2];
  e.goalY = path[path.length - 1];
  e.stuck = 0;
  return true;
}

/**
 * Route for a unit of team B, searched in the mirror image of the map and mirrored back. The search breaks ties
 * between equally short routes by cell index, which is not left-right symmetric; searching for team B in the
 * mirrored map gives both teams routes of exactly the same shape in mirrored situations. Returns null if the map
 * is not symmetric along the route, in which case the caller searches directly.
 */
function mirroredPath(g: Grid, world: World, sx: number, sy: number, gx: number, gy: number, radius: number): number[] | null {
  const path = findPath(g, world.pathScratch, g.width - sx, sy, g.width - gx, gy, radius);
  if (!path) return null;
  const mask = radius <= 0.55 ? g.free : navMaskFor(g, radius).nav;
  let px = sx;
  let py = sy;
  for (let i = 0; i < path.length; i += 2) {
    path[i] = g.width - path[i];
    if (!lineClear(g, mask, px, py, path[i], path[i + 1])) return null;
    px = path[i];
    py = path[i + 1];
  }
  return path;
}

/**
 * A goal that has shifted only a little while the unit is still on its way keeps the route: the last leg is bent
 * to the new goal if that leg is walkable. Saves a search for every small correction of a far goal.
 */
function retarget(g: Grid, e: Entity, gx: number, gy: number): boolean {
  const n = e.path.length;
  if (e.pathIdx >= n || n < 2) return false;
  const dx = gx - e.path[n - 2];
  const dy = gy - e.path[n - 1];
  if (dx * dx + dy * dy > RETARGET_RADIUS * RETARGET_RADIUS) return false;
  const fromLast = e.pathIdx <= n - 4;
  const px = fromLast ? e.path[n - 4] : e.x;
  const py = fromLast ? e.path[n - 3] : e.y;
  if (!lineClear(g, navMaskFor(g, e.radius).nav, px, py, gx, gy)) return false;
  e.path[n - 2] = gx;
  e.path[n - 1] = gy;
  e.goalX = gx;
  e.goalY = gy;
  return true;
}

/** Walks straight at a nearby point without planning; walls are handled by collision and the stuck guard. */
export function steerTo(e: Entity, x: number, y: number): void {
  if (e.path.length === 2) {
    e.path[0] = x;
    e.path[1] = y;
  } else {
    e.path = [x, y];
  }
  e.pathIdx = 0;
  e.goalX = x;
  e.goalY = y;
}

export function stopMoving(e: Entity): void {
  if (e.path.length !== 0) e.path = [];
  e.pathIdx = 0;
  e.stuck = 0;
}

export function isMoving(e: Entity): boolean {
  return e.pathIdx < e.path.length;
}

/** True while a unit may not walk: rooted, stunned, knocked up, sleeping, suppressed, in stasis, or busy. */
function held(e: Entity, tick: number): boolean {
  return (e.cc & (CC_HARD | CC_ROOT)) !== 0 || (e.prot & PROT_STASIS) !== 0 || tick < e.busyUntil;
}

/** Forced walk under taunt (toward taunter until in attack range), forced_attack, charm (toward source), or fear (away from source). */
function forcedStep(ctx: MatchContext, world: World, e: Entity): void {
  const fc = forcedControl(world, e);
  if (!fc) return;
  const src = getEntity(world, fc.sourceId);
  if (!src || !src.alive || src.removed) return;
  if (fc.kind === "taunt" || fc.kind === "forced_attack") {
    if (!isAttackable(src) || inAttackRange(e, src)) return;
  }
  const dx = fc.kind === "fear" ? e.x - src.x : src.x - e.x;
  const dy = fc.kind === "fear" ? e.y - src.y : src.y - e.y;
  const d = Math.sqrt(dx * dx + dy * dy);
  if (d < 1e-6) return;
  const step = fc.kind === "fear" ? e.speed : Math.min(e.speed, Math.max(0, d - (e.radius + src.radius)));
  if (step <= 0) return;
  const ux = dx / d;
  const uy = dy / d;
  let nx = e.x + ux * step;
  let ny = e.y + uy * step;
  // Camp monsters under charm/fear/taunt stay bounded within their camp leash.
  if (e.kind === "neutral" && e.campId >= 0) {
    const leash = ctx.rules.camps.leash;
    const ldx = nx - e.homeX;
    const ldy = ny - e.homeY;
    const ld2 = ldx * ldx + ldy * ldy;
    if (ld2 > leash * leash) {
      const ld = Math.sqrt(ld2);
      nx = e.homeX + (ldx / ld) * leash;
      ny = e.homeY + (ldy / ld) * leash;
    }
  }
  const movedX = nx - e.x;
  const movedY = ny - e.y;
  e.x = nx;
  e.y = ny;
  e.facingX = ux;
  e.facingY = uy;
  e.walked = Math.sqrt(movedX * movedX + movedY * movedY);
}

/** True while a unit is in the air (a leap): it passes walls and bodies. */
function flying(e: Entity): boolean {
  return e.dispTicks > 0 && e.dispKind === DISP_LEAP;
}

/**
 * One tick of a dash, leap, push or pull. When it ends, an Operative that was on its way plans its route again
 * from where it now stands.
 */
function displaceStep(ctx: MatchContext, world: World, e: Entity): void {
  e.x += e.dispVX;
  e.y += e.dispVY;
  e.dispTicks--;
  if (e.dispTicks > 0) return;
  e.dispKind = DISP_NONE;
  if (e.kind === "operative") {
    // A chased target gets a fresh route; a move order keeps its goal.
    e.chaseX = -1e9;
    e.chaseY = -1e9;
    if (e.pathIdx < e.path.length && !setGoal(ctx, world, e, e.goalX, e.goalY)) stopMoving(e);
  }
}

function followPath(e: Entity): void {
  let budget = e.speed;
  const start = budget;
  while (budget > 0 && e.pathIdx < e.path.length) {
    const dx = e.path[e.pathIdx] - e.x;
    const dy = e.path[e.pathIdx + 1] - e.y;
    const d = Math.sqrt(dx * dx + dy * dy);
    if (d <= budget) {
      if (d > 1e-6) {
        e.facingX = dx / d;
        e.facingY = dy / d;
      }
      e.x = e.path[e.pathIdx];
      e.y = e.path[e.pathIdx + 1];
      e.pathIdx += 2;
      budget -= d;
    } else {
      const ux = dx / d;
      const uy = dy / d;
      e.facingX = ux;
      e.facingY = uy;
      e.x += ux * budget;
      e.y += uy * budget;
      budget = 0;
    }
  }
  e.walked = start - budget;
}

/** Pushes a circle out of blocked cells. */
export function resolveWalls(grid: Grid, e: Entity): void {
  const cell = grid.cell;
  const r = e.radius;
  for (let iter = 0; iter < 3; iter++) {
    let touched = false;
    const cx0 = Math.floor((e.x - r) / cell);
    const cx1 = Math.floor((e.x + r) / cell);
    const cy0 = Math.floor((e.y - r) / cell);
    const cy1 = Math.floor((e.y + r) / cell);
    for (let cy = cy0; cy <= cy1; cy++) {
      for (let cx = cx0; cx <= cx1; cx++) {
        const outside = cx < 0 || cy < 0 || cx >= grid.cols || cy >= grid.rows;
        if (!outside && grid.free[cy * grid.cols + cx] === 1) continue;
        const nx = Math.max(cx * cell, Math.min((cx + 1) * cell, e.x));
        const ny = Math.max(cy * cell, Math.min((cy + 1) * cell, e.y));
        const dx = e.x - nx;
        const dy = e.y - ny;
        const d2 = dx * dx + dy * dy;
        if (d2 >= r * r) continue;
        if (d2 < 1e-12) {
          // The centre itself is inside a wall: put the unit back onto the nearest routable cell.
          const c = nearestNavCell(grid, e.x, e.y, e.x, e.y, 12, navMaskFor(grid, r).nav);
          if (c !== -1) {
            const ccx = c % grid.cols;
            e.x = (ccx + 0.5) * cell;
            e.y = ((c - ccx) / grid.cols + 0.5) * cell;
          }
          return;
        }
        const d = Math.sqrt(d2);
        e.x += (dx / d) * (r - d);
        e.y += (dy / d) * (r - d);
        touched = true;
      }
    }
    if (!touched) return;
  }
}

function isBody(e: Entity): boolean {
  return e.alive && !e.removed && (e.kind === "operative" || e.kind === "drone" || e.kind === "neutral") && !flying(e) && !e.terrainPass;
}

/** Computes all pushes from the positions after the move, then applies them, so the result has no unit order. */
function separate(ctx: MatchContext, world: World): void {
  const baseR = ctx.balance.operative.radius;
  const index = world.spatial;
  const list = world.entities;
  for (let i = 0; i < list.length; i++) {
    const a = list[i];
    // Stealthed bodies do not push or deflect visible units (prevents body-blocking fog leaks).
    if (!isBody(a) || a.stealth > 0) continue;
    const reach = a.radius + MAX_RADIUS;
    const c0 = bucketCol(index, a.x - reach);
    const c1 = bucketCol(index, a.x + reach);
    const r0 = bucketRow(index, a.y - reach);
    const r1 = bucketRow(index, a.y + reach);
    for (let r = r0; r <= r1; r++) {
      for (let c = c0; c <= c1; c++) {
        const bucket = index.buckets[r * index.cols + c];
        const count = index.counts[r * index.cols + c];
        for (let k = 0; k < count; k++) {
          const b = bucket[k];
          if (b.id <= a.id || !isBody(b) || b.stealth > 0) continue;
          let dx = b.x - a.x;
          let dy = b.y - a.y;
          const min = a.radius + b.radius;
          const d2 = dx * dx + dy * dy;
          if (d2 >= min * min) continue;
          let d = Math.sqrt(d2);
          if (d < 1e-6) {
            // Allies that converged on a waypoint can keep the sides they arrived from. If they
            // started together, make room across their facing instead of pushing down the same path.
            const allies = a.team === b.team && a.kind === "operative" && b.kind === "operative";
            dx = allies ? b.prevX - a.prevX : 0;
            dy = allies ? b.prevY - a.prevY : 0;
            d = Math.sqrt(dx * dx + dy * dy);
            if (d < 1e-6) {
              dx = allies ? -a.facingY : 1;
              dy = allies ? a.facingX : 0;
              d = 1;
            }
          }
          const overlap = (min - (d2 < 1e-12 ? 0 : d)) * SEPARATION_STIFFNESS;
          const aFixed = a.speed === 0;
          const bFixed = b.speed === 0;
          if (aFixed && bFixed) continue;
          const rA = a.kind === "operative" ? a.radius / baseR : 1;
          const rB = b.kind === "operative" ? b.radius / baseR : 1;
          const massA = rA * rA;
          const massB = rB * rB;
          const shareA = aFixed ? 0 : bFixed ? 1 : massB / (massA + massB);
          const ux = dx / d;
          const uy = dy / d;
          a.pushX -= ux * overlap * shareA;
          a.pushY -= uy * overlap * shareA;
          b.pushX += ux * overlap * (1 - shareA);
          b.pushY += uy * overlap * (1 - shareA);
        }
      }
    }
  }
}

export function moveUnits(ctx: MatchContext, world: World): void {
  const list = world.entities;
  const tick = world.tick;
  for (let i = 0; i < list.length; i++) {
    const e = list[i];
    if (e.walked !== 0) e.walked = 0;
    if (e.dispTicks > 0) {
      // A displacement replaces the unit's own walking for as long as it lasts.
      if (e.alive && !e.removed) displaceStep(ctx, world, e);
      else e.dispTicks = 0;
      continue;
    }
    if (e.speed > 0 && (isBody(e) || (e.alive && !e.removed && e.terrainPass && (e.kind === "operative" || e.kind === "drone" || e.kind === "neutral") && !flying(e))) && !held(e, tick)) {
      if ((e.cc & CC_FORCED) !== 0) forcedStep(ctx, world, e);
      else if (e.pathIdx < e.path.length) followPath(e);
    }
  }
  rebuildSpatialIndex(world.spatial, list);
  separate(ctx, world);
  const tempWalls = world.tempWalls;
  for (let i = 0; i < list.length; i++) {
    const e = list[i];
    if (!e.alive || e.removed || (e.kind !== "operative" && e.kind !== "drone" && e.kind !== "neutral")) continue;
    if (flying(e)) {
      // In the air: no pushes, no walls. The landing point was checked when the leap began.
      e.prevX = e.x;
      e.prevY = e.y;
      e.stillSince = tick + 1;
      continue;
    }
    if (e.speed === 0) continue;
    if (e.pushX !== 0 || e.pushY !== 0) {
      e.x += e.pushX;
      e.y += e.pushY;
      e.pushX = 0;
      e.pushY = 0;
    }
    if (e.terrainPass) {
      e.x = Math.max(0.5, Math.min(ctx.grid.width - 0.5, e.x));
      e.y = Math.max(0.5, Math.min(ctx.grid.height - 0.5, e.y));
    } else {
      resolveWalls(ctx.grid, e);
      // Push bodies out of temporary Program-created walls (wld.wall, wld.enclosure).
      for (let w = 0; w < tempWalls.length; w++) {
        const wall = tempWalls[w];
        if (wall.removed || !wall.alive || !stopsBody(wall, e.team)) continue;
        let dx = e.x - wall.x;
        let dy = e.y - wall.y;
        const min = e.radius + wall.radius;
        const d2 = dx * dx + dy * dy;
        if (d2 >= min * min) continue;
        let d = Math.sqrt(d2);
        if (d < 1e-6) {
          dx = 1;
          dy = 0;
          d = 1;
        }
        e.x += (dx / d) * (min - d);
        e.y += (dy / d) * (min - d);
      }
      if (tempWalls.length > 0) resolveWalls(ctx.grid, e);
    }
    if (e.x !== e.prevX || e.y !== e.prevY) e.stillSince = tick + 1;
    if (e.pathIdx < e.path.length && e.dispTicks === 0 && !held(e, tick)) {
      const mx = e.x - e.prevX;
      const my = e.y - e.prevY;
      const need = e.speed * 0.2;
      if (mx * mx + my * my < need * need) {
        e.stuck++;
        if (e.stuck >= STUCK_TICKS) {
          // A new plan from where the unit stands. The old route is dropped first: with it in place, setGoal
          // would find the goal unchanged and keep the very route the unit is stuck on.
          const gx = e.goalX;
          const gy = e.goalY;
          stopMoving(e);
          setGoal(ctx, world, e, gx, gy);
        }
      } else {
        e.stuck = 0;
      }
    }
    e.prevX = e.x;
    e.prevY = e.y;
  }
}
