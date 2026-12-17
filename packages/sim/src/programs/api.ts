// What block modules work with at run time: the effect queue, unit queries, amounts and damage.
// Nothing here knows a concrete block.
import type { DamageType } from "../content/data.ts";
import type { DamageInstance, Entity } from "../types.ts";
import { PROT_STASIS, PROT_UNTARGETABLE } from "../types.ts";
import { getEntity } from "../world/entity.ts";
import { queryRadius } from "../world/spatial.ts";
import type { Amount, CNode, Exec, FxCtx, FxEvent, Rt } from "./types.ts";
import { childCtx } from "./types.ts";
import { BODY_SCALE_KEYS, capAmountScaled, readEntityStat } from "./scaling.ts";

/** Largest body radius, for area queries (a Core has 3 m). */
export const MAX_UNIT_RADIUS = 3;
/** Per-seat immediate effect resolutions allowed in a single tick. Exceeding it drops only that seat's excess. */
export const SEAT_TICK_LIMIT = 2000;
/** Per-seat delayed events allowed in `world.fxDelayed` at once. */
export const MAX_DELAYED_PER_SEAT = 256;

/** Whole ticks for a duration in seconds; a positive duration lasts at least one tick. */
export function ticksOf(rt: Rt, seconds: number): number {
  if (seconds <= 0) return 0;
  return Math.max(1, Math.round(seconds * rt.ctx.rules.tickRate));
}

// ---- the effect queue ------------------------------------------------------------------------------------------

/**
 * Queues one node. With no delay it resolves in the current tick, after everything queued before it; with a
 * delay it resolves that many ticks later. Effects never call each other directly.
 */
export function enqueue(rt: Rt, x: Exec, node: number, c: FxCtx, delayTicks = 0): void {
  const world = rt.world;
  const seat = x.seat;
  if (delayTicks <= 0) {
    if (x.expiresAt !== undefined && world.tick >= x.expiresAt) return;
    if (seat >= 0 && seat < world.seatFxQueued.length) {
      if (world.seatFxQueued[seat] >= SEAT_TICK_LIMIT) return;
      world.seatFxQueued[seat]++;
    }
    world.fxQueue.push({ due: world.tick, seq: world.fxSeq++, exec: x, node, c });
    return;
  }
  const due = world.tick + delayTicks;
  if (x.expiresAt !== undefined && due >= x.expiresAt) return;
  const list = world.fxDelayed;
  if (seat >= 0) {
    let owned = 0;
    for (let k = 0; k < list.length; k++) if (list[k].exec.seat === seat) owned++;
    if (owned >= MAX_DELAYED_PER_SEAT) return;
  }
  const ev: FxEvent = { due, seq: world.fxSeq++, exec: x, node, c };
  // Kept ordered by due tick, then by sequence number. New events mostly belong at the end.
  let i = list.length;
  while (i > 0 && list[i - 1].due > ev.due) i--;
  list.splice(i, 0, ev);
}

/** Queues every child in a slot of `n`, each with its own copy of the context. */
export function run(rt: Rt, x: Exec, n: CNode, slot: string, c: FxCtx, delayTicks = 0): void {
  const kids = n.kids[slot];
  if (!kids) return;
  for (let i = 0; i < kids.length; i++) enqueue(rt, x, kids[i], childCtx(c), delayTicks);
}

// ---- units ------------------------------------------------------------------------------------------------------

/** The four kinds that have a body and Integrity. */
export function isUnit(e: Entity): boolean {
  return e.kind === "operative" || e.kind === "drone" || e.kind === "neutral" || e.kind === "structure";
}

/** A living unit by id, or undefined. */
export function liveUnit(rt: Rt, id: number): Entity | undefined {
  if (id === 0) return undefined;
  const e = getEntity(rt.world, id);
  return e && e.alive && !e.removed && !e.inert && isUnit(e) ? e : undefined;
}

/** The owner's Operative. It exists for the whole match, alive or not. */
export function ownerOf(rt: Rt, x: Exec): Entity {
  return getEntity(rt.world, x.ownerId) as Entity;
}

/** Units that can carry statuses and be moved: structures cannot. */
export function controllable(e: Entity): boolean {
  return e.kind === "operative" || e.kind === "drone" || e.kind === "neutral";
}

/** True for the Pit Boss Wrecker neutral objective (campId < 0), which is immune to all CC, displacement, exile, and execute. */
export function isObjectiveBoss(e: Entity): boolean {
  return e.kind === "neutral" && e.campId < 0;
}

/** True for the captured marching Wrecker siege mech, which resists execute, swap, banish, and heavy displacement. */
export function isMarchingWrecker(e: Entity): boolean {
  return e.kind === "drone" && e.subtype === "wrecker";
}

/** Class of a unit as deliveries name it in `affects`. */
export function classOf(e: Entity): string {
  return e.kind;
}

/**
 * Class of a unit as recharge sources name it, seen from a team: enemyOperative, enemyDrone, ownDrone, neutral,
 * or summon. Returns "" for everything else (e.g. structures or allied summons).
 */
export function rechargeClass(team: number, e: Entity): string {
  if (e.isSummon) return e.team !== team ? "summon" : "";
  if (e.kind === "operative") return e.team !== team ? "enemyOperative" : "";
  if (e.kind === "drone") return e.team !== team ? "enemyDrone" : "ownDrone";
  if (e.kind === "neutral") return "neutral";
  return "";
}

/**
 * True if a delivery with the parameters `side` and `affects` may hit the unit. There is no friendly fire:
 * what an effect then does to the unit is filtered again by the effect itself (hostile or helpful).
 */
export function accepts(x: Exec, n: CNode, e: Entity): boolean {
  if (!e.alive || e.removed || e.inert || !isUnit(e)) return false;
  if ((e.prot & (PROT_UNTARGETABLE | PROT_STASIS)) !== 0) return false;
  const side = n.p.side as string;
  const enemy = e.team !== x.team;
  if (side === "enemy" && !enemy) return false;
  if (side === "ally" && enemy) return false;
  const affects = n.p.affects as string[];
  if (affects.indexOf(e.kind) < 0) return false;
  // Structures that cannot be damaged right now are not hit at all, so nothing stops or procs on them.
  if (e.kind === "structure" && (!enemy || !e.vulnerable)) return false;
  return true;
}

/** Living units whose body touches the circle, ordered by id. */
export function unitsInCircle(rt: Rt, x: number, y: number, radius: number): Entity[] {
  const found = queryRadius(rt.world.spatial, x, y, radius + MAX_UNIT_RADIUS, rt.world.queryScratch);
  const out: Entity[] = [];
  for (let i = 0; i < found.length; i++) {
    const e = found[i];
    if (!e.alive || e.removed || !isUnit(e)) continue;
    const dx = e.x - x;
    const dy = e.y - y;
    const reach = radius + e.radius;
    if (dx * dx + dy * dy <= reach * reach) out.push(e);
  }
  out.sort((a, b) => a.id - b.id);
  return out;
}

/** Context for the children of a delivery that hit `e`: the unit becomes the target, its place the place. */
export function hitCtx(c: FxCtx, e: Entity): FxCtx {
  const k = childCtx(c);
  k.targetId = e.id;
  k.sx = c.x;
  k.sy = c.y;
  k.x = e.x;
  k.y = e.y;
  return k;
}

/**
 * Rule variant `waveRules.areaDroneHits`: the share of its amounts that one hit of an area deals to each Drone
 * it touches. The area has that many Drones' worth of damage for Drones; if it touches more, they share it
 * equally. 1 while the variant is off or few enough Drones are touched. Only enemy Drones count and share:
 * Operatives, camps and structures in the same area take the full amount, and so do Drones of the owner's team
 * in an area that touches both sides. What a hit on a Drone sets off in turn (an explosion at the Drone, say)
 * inherits the Drone's share.
 */
function droneShare(rt: Rt, x: Exec, n: CNode, units: Entity[]): number {
  const hits = rt.ctx.rules.waves.areaDroneHits;
  if (hits <= 0) return 1;
  let drones = 0;
  for (let i = 0; i < units.length; i++) if (units[i].kind === "drone" && units[i].team !== x.team && accepts(x, n, units[i])) drones++;
  return drones > hits ? hits / drones : 1;
}

/**
 * Runs the children in `slot` once for every accepted unit in the list, in id order. This is one hit of an area:
 * every delivery that touches several units at once comes through here (circle, nova, cone, line area, the
 * pulse of a zone), so the Drone share of the wave rules applies to all of them alike.
 */
export function runOnUnits(rt: Rt, x: Exec, n: CNode, slot: string, c: FxCtx, units: Entity[]): number {
  const share = droneShare(rt, x, n, units);
  const dedupArea = !n.atCast && (n.block === "del.nova" || n.block === "del.circle" || n.block === "del.cone" || n.block === "del.line_area");
  let count = 0;
  for (let i = 0; i < units.length; i++) {
    if (!accepts(x, n, units[i])) continue;
    if (dedupArea) {
      const hitKey = `area_hit:${x.prog.id}:${n.idx}:${units[i].id}:${rt.world.tick}`;
      if (x.act.used[hitKey]) continue;
      x.act.used[hitKey] = 1;
    }
    const k = hitCtx(c, units[i]);
    if (share < 1 && units[i].kind === "drone" && units[i].team !== x.team) k.mul *= share;
    run(rt, x, n, slot, k);
    count++;
  }
  return count;
}

// ---- amounts and damage -----------------------------------------------------------------------------------------

/**
 * Evaluates an Amount now. Body-stat scaling reads strictly purchased base stats (invariant: Feedback) and is
 * capped relative to `a.flat` and the parameter's `max` (invariant: Scaling).
 */
export function evalAmount(rt: Rt, x: Exec, c: FxCtx, a: Amount, max = 5000): number {
  const o = ownerOf(rt, x);
  const hz = rt.ctx.rules.tickRate;
  let scaled = 0;
  for (let i = 0; i < BODY_SCALE_KEYS.length; i++) {
    const k = BODY_SCALE_KEYS[i];
    const coeff = a[k];
    if (coeff !== 0) scaled += coeff * readEntityStat(o, k, hz);
  }
  let v = a.flat + capAmountScaled(a, scaled, max);
  if (a.perStack !== 0) v += a.perStack * c.stacks;
  if (a.perMetre !== 0) v += a.perMetre * c.dist;
  return v * c.mul;
}

/**
 * Queues damage on a unit. It is applied with all other damage of the tick. `direct` marks a hit that counts
 * for recharge sources and on-hit Daemons; ticks of damage over time are not direct.
 */
export function dealDamage(rt: Rt, x: Exec, n: CNode, target: Entity, amount: number, type: DamageType, direct: boolean, fromEcho = false): void {
  if (amount <= 0) return;
  // Programs deal reduced damage to structures; with the wave rule `programDroneDamageFactor` also to Drones.
  const factor = target.kind === "structure" ? rt.ctx.rules.programs.structureDamageFactor : target.kind === "drone" ? rt.ctx.rules.waves.programDroneDamageFactor : 1;
  const inst: DamageInstance = {
    targetId: target.id,
    amount: amount * factor,
    type,
    sourceKind: direct ? (x.reflect ? "reflect" : x.kind === "daemon" ? "daemon" : "program") : "dot",
    attackerId: x.ownerId,
    attackerTeam: x.team,
    attackerSeat: x.seat,
    programId: x.prog.id,
    tick: rt.world.tick,
    exec: x,
    node: n.idx,
    directHit: direct,
    ...(fromEcho ? { fromEcho: true } : {}),
  };
  rt.world.damageQueue.push(inst);
}

/** Unit vector from (ax, ay) to (bx, by); the fallback direction if the two points coincide. */
export function unitVector(ax: number, ay: number, bx: number, by: number, fx: number, fy: number): [number, number] {
  const dx = bx - ax;
  const dy = by - ay;
  const d = Math.sqrt(dx * dx + dy * dy);
  if (d < 1e-6) return [fx, fy];
  return [dx / d, dy / d];
}
