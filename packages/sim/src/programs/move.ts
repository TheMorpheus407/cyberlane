// Displacement: dashes, leaps, blinks, pushes and pulls. A displacement in progress replaces the unit's own
// walking (systems/movement.ts); it is a fixed number of ticks at a fixed step, so it is exact and replayable.
import { setGoal } from "../systems/movement.ts";
import { refreshEntityVision } from "../systems/vision.ts";
import type { Entity } from "../types.ts";
import { DISP_LEAP, DISP_PUSH, ORDER_ATTACK, ORDER_MOVE, ORDER_NONE, PROT_CC_IMMUNE, PROT_STASIS } from "../types.ts";
import { isNav } from "../world/grid.ts";
import { controllable, isMarchingWrecker, isObjectiveBoss } from "./api.ts";
import type { Rt } from "./types.ts";

/** Step in metres when a landing point is searched back along the line. */
const LANDING_STEP = 0.25;

/**
 * An Operative that leaves its place other than on foot or by a push (dash, leap, blink, grapple, swap, return,
 * rewind, portal) is no longer attacking: its attack order and its attack-move end, so that it does not turn
 * round to its old target where it lands. After a gap closer of its own (`own`) it stands where
 * it lands: a walk order given before its latest cast ends too, so it does not walk back to a point clicked before;
 * what was ordered from that cast on stays, and it takes no target by itself for the guard's pause (content,
 * `operative.guard.pauseSeconds`). Moved by others, it keeps its walk order. `towardId` names the unit the movement
 * goes at: an attack order on that very unit stays, since closing in on the target is no escape.
 */
function endOrders(rt: Rt, e: Entity, towardId: number, own: boolean): void {
  if (e.kind !== "operative" || (own && e.orderSeq > e.castSeq)) return;
  if (e.order === ORDER_ATTACK && e.targetId !== 0 && e.targetId === towardId) return;
  e.amActive = false;
  // Where it lands is the place it stands guard at (systems/orders.ts). After a gap closer of its own it takes no
  // target by itself for a while and forgets who damaged it before: it does not turn round where it lands.
  e.guardPlaced = false;
  if (own && rt.ctx.rules.guard.leash > 0) {
    e.guardTick = rt.world.tick + rt.ctx.rules.guard.pauseTicks;
    e.aggroId = 0;
  }
  if (e.order !== ORDER_ATTACK && !own) return;
  e.order = ORDER_NONE;
  e.targetId = 0;
  e.allowOwn = false;
  e.keepAttacking = false;
  e.selfTarget = false;
  e.path = [];
  e.pathIdx = 0;
}

/**
 * Starts moving `e` by `distance` metres along the unit vector (ux, uy) at `speed` metres per second.
 * A dash or a push is stopped by walls as any body is; a leap ignores them and must be given a legal landing.
 * `towardId` is the unit a dash or grapple closes in on; `own` is true for a movement of the unit's own Program
 * (see endOrders).
 */
export function displace(rt: Rt, e: Entity, ux: number, uy: number, distance: number, speed: number, kind: number, towardId = 0, own = false): void {
  if (distance <= 0 || !controllable(e) || !e.alive) return;
  if (kind !== DISP_PUSH) endOrders(rt, e, towardId, own);
  const perTick = speed / rt.ctx.rules.tickRate;
  const ticks = Math.max(1, Math.ceil(distance / perTick - 1e-9));
  const step = distance / ticks;
  e.dispTicks = ticks;
  e.dispVX = ux * step;
  e.dispVY = uy * step;
  e.dispKind = kind;
}

/** A push or pull: the same movement, and the unit cannot act while it lasts. Enforces objective immunities and camp leash. */
export function push(rt: Rt, e: Entity, ux: number, uy: number, distance: number, speed: number): void {
  // Pit Boss Wrecker (campId < 0) and inert objectives are immune to all forced displacement.
  if (e.inert || isObjectiveBoss(e)) return;
  // A unit in the middle of a leap, in stasis, or CC-immune is not pushed around.
  if ((e.dispTicks > 0 && e.dispKind === DISP_LEAP) || (e.prot & (PROT_STASIS | PROT_CC_IMMUNE)) !== 0) return;
  let dist = distance;
  if (isMarchingWrecker(e)) dist = Math.min(dist, 2);
  const baseRadius = rt.ctx.rules.operative.radius;
  const resist = e.kind === "operative" && e.radius > baseRadius ? baseRadius / e.radius : 1;
  dist *= resist;
  // Camp monsters cannot be displaced outside their camp leash circle.
  if (e.kind === "neutral" && e.campId >= 0) {
    const leash = rt.ctx.rules.camps.leash;
    const ox = e.x - e.homeX;
    const oy = e.y - e.homeY;
    const endX = ox + ux * dist;
    const endY = oy + uy * dist;
    if (endX * endX + endY * endY > leash * leash) {
      // Solve |o + t*u|^2 = leash^2 for largest valid t in [0, dist].
      const b = ox * ux + oy * uy;
      const c = ox * ox + oy * oy - leash * leash;
      const disc = b * b - c;
      if (disc <= 0) return;
      const maxT = -b + Math.sqrt(disc);
      dist = Math.max(0, Math.min(dist, maxT));
      if (dist <= 0.05) return;
    }
  }
  displace(rt, e, ux, uy, dist, speed, DISP_PUSH);
}

/**
 * The point furthest along the line from the unit toward (tx, ty) where a unit centre may stand. Walls in
 * between do not matter (blink, leap), only the landing does.
 */
export function landingPoint(rt: Rt, e: Entity, tx: number, ty: number): [number, number] {
  const g = rt.ctx.grid;
  const dx = tx - e.x;
  const dy = ty - e.y;
  const d = Math.sqrt(dx * dx + dy * dy);
  if (d < 1e-6) return [e.x, e.y];
  const steps = Math.ceil(d / LANDING_STEP);
  for (let i = steps; i > 0; i--) {
    const f = i / steps;
    const x = e.x + dx * f;
    const y = e.y + dy * f;
    if (isNav(g, x, y, e.radius)) return [x, y];
  }
  return [e.x, e.y];
}

/**
 * Puts a unit somewhere at once, drops its route, and refreshes its visibility at the destination. `own` is true
 * for a movement of the unit's own Program: a walk ordered from its cast on goes on from the landing point.
 */
export function relocate(rt: Rt, e: Entity, x: number, y: number, own = false): void {
  endOrders(rt, e, 0, own);
  e.x = x;
  e.y = y;
  e.prevX = x;
  e.prevY = y;
  e.path = [];
  e.pathIdx = 0;
  e.stuck = 0;
  e.dispTicks = 0;
  // Forces a fresh route to a chased target.
  e.chaseX = -1e9;
  e.chaseY = -1e9;
  if (own && e.order === ORDER_MOVE && !setGoal(rt.ctx, rt.world, e, e.goalX, e.goalY)) e.order = ORDER_NONE;
  refreshEntityVision(rt.ctx, rt.world, e);
}
