// The Program runtime: lifecycle hooks and the per-tick queue phase.
// Casting/equipping live in casting.ts; triggered Daemons live in triggers.ts; execution helpers live in exec.ts.
import type { Entity, Player } from "../types.ts";
import { getEntity } from "../world/entity.ts";
import { SEAT_TICK_LIMIT, enqueue, liveUnit, ownerOf } from "./api.ts";
import { cancelCasting, updateCasting, updateStanding } from "./casting.ts";
import { tickCharges } from "./charges.ts";
import { hasStanding, ownerEntity, startStanding, stopStanding } from "./exec.ts";
import { tickZones } from "./objects.ts";
import { resolveScaledNodeForEntity } from "./scaling.ts";
import { clearStatusesOf, consumeSpellShield, expireStatuses, flushDirty } from "./status.ts";
import type { CNode, Exec, FxCtx, Rt, Status } from "./types.ts";

export { newExec } from "./exec.ts";
export type { CastCommand } from "./casting.ts";
export { castProgram, equipPrograms, grantPrograms, interruptByOwner, revokePrograms } from "./casting.ts";
export { attackLanded, damageTaken, fireOnDeath, fireOnKill, lowHealthCheck, programHit } from "./triggers.ts";

// ---- life and death ---------------------------------------------------------------------------------------------

/** An Operative died: its casts end, its always-on effects end, its statuses are gone. Charges stay as they are. */
export function ownerDied(rt: Rt, player: Player, e: Entity): void {
  cancelCasting(rt, player, "died");
  player.copy = undefined;
  player.lastSeenCast[0] = undefined;
  player.lastSeenCast[1] = undefined;
  for (const ps of player.programs) {
    stopStanding(rt, ps);
    ps.stage = 0;
  }
  for (const ps of player.granted) stopStanding(rt, ps);
  clearStatusesOf(rt, e);
  e.dispTicks = 0;
  e.busyUntil = 0;
  flushDirty(rt);
}

export function ownerRespawned(rt: Rt, player: Player, e: Entity): void {
  e.aliveSince = rt.world.tick;
  e.hurtTick = -1;
  e.stillSince = rt.world.tick;
  for (const ps of player.programs.concat(player.granted)) {
    if (ps.prog.kind === "passive" && ps.live === null && hasStanding(ps.prog)) startStanding(rt, player, ps);
  }
}

/** A Drone or neutral died: its statuses go with it. */
export function unitDied(rt: Rt, e: Entity): void {
  clearStatusesOf(rt, e);
  e.dispTicks = 0;
}

// ---- the Program phase of a tick --------------------------------------------------------------------------------

/**
 * True when a trigger runs `n` itself: `n` stands in the trigger's slot, or below it only in conditions and delays,
 * which hand on the trigger's unit. Then no delivery chose that unit for `n`.
 */
function runByTrigger(nodes: readonly CNode[], n: CNode): boolean {
  let cur = n;
  while (cur.parent >= 0) {
    const holder = nodes[cur.parent];
    if (holder.spec.category === "trigger") return true;
    const open = cur.slot.indexOf("[");
    const ss = holder.spec.slots[open < 0 ? cur.slot : cur.slot.slice(0, open)];
    if (ss === undefined || ss.target !== "inherit") return false;
    cur = holder;
  }
  return false;
}

function resolveNode(rt: Rt, x: Exec, n: CNode, c: FxCtx): void {
  const spec = n.spec;
  if (!spec.resolve) return;
  if (spec.category === "effect" && (spec.hostile || spec.helpful)) {
    let t = liveUnit(rt, c.targetId);
    if (spec.helpful && (c.targetId === 0 || ((t === undefined || t.team !== x.team) && runByTrigger(x.prog.nodes, n)))) {
      // A helpful effect without a delivery lands on the owner: alone in a cast or a passive, and where a trigger
      // runs it itself. The unit a trigger names is an enemy (the one hit, or the one that hurt the owner), which a
      // helpful effect never serves, so a shield or a heal in an on-hit Daemon is the owner's.
      const o = getEntity(rt.world, x.ownerId) as Entity;
      if (!o.alive) return;
      c.targetId = o.id;
      t = o;
    }
    if (!t) return;
    const enemy = t.team !== x.team;
    // No friendly fire. The one exception is the owner, when the definition itself chose it (del.self).
    if (spec.hostile && !enemy && !(c.self && t.id === x.ownerId)) return;
    if (spec.helpful && enemy) return;
    // Spell shield negates the next hostile Program/Daemon activation hitting the target (including sibling effects).
    if (spec.hostile && enemy && consumeSpellShield(rt, t, x)) return;
  }
  const resolved = n.scales ? resolveScaledNodeForEntity(n, ownerOf(rt, x), rt.ctx.rules.tickRate) : n;
  spec.resolve(rt, resolved, c, x);
}

/** Resolves everything in the queue, in order, enforcing an isolated per-seat tick budget so one player's flood never drops another's effects. */
export function drain(rt: Rt): void {
  const q = rt.world.fxQueue;
  const resolved = new Array<number>(rt.world.players.length).fill(0);
  let i = 0;
  while (i < q.length) {
    const ev = q[i++];
    const seat = ev.exec.seat;
    if (seat >= 0 && seat < resolved.length) {
      if (resolved[seat] >= SEAT_TICK_LIMIT) continue;
      resolved[seat]++;
    }
    resolveNode(rt, ev.exec, ev.exec.prog.nodes[ev.node], ev.c);
    if (rt.world.statusDirty.length > 0) flushDirty(rt);
  }
  q.length = 0;
  rt.world.seatFxQueued.fill(0);
}

/**
 * The Program phase of a tick, after movement, shots and new attacks, before damage is applied:
 *  1. per player in seat order: wind-ups and channels, toggles, periodic triggers;
 *  2. recharge by time, standing still, cover and distance;
 *  3. statuses: expiry, pulses of damage and healing over time;
 *  4. zones, telegraphs and traps in id order;
 *  5. delayed effects that are due;
 *  6. the queue is resolved front to back; changed stats are derived uniformly after each node.
 */
export function updatePrograms(rt: Rt): void {
  const world = rt.world;
  for (const player of world.players) {
    if (player.usedLocks.length > 0) {
      let w = 0;
      for (let i = 0; i < player.usedLocks.length; i++) {
        if (player.usedLocks[i].until > world.tick) player.usedLocks[w++] = player.usedLocks[i];
      }
      player.usedLocks.length = w;
    }
    if (player.copy && player.copy.until <= world.tick) player.copy = undefined;
    const e = ownerEntity(rt, player);
    if (player.casting !== null || player.channel !== null) updateCasting(rt, player, e);
    if (player.programs.length > 0) updateStanding(rt, player, e, player.programs);
    if (player.granted.length > 0) updateStanding(rt, player, e, player.granted);
  }
  tickCharges(rt);
  const due: Status[] = [];
  expireStatuses(rt, due);
  if (world.statusDirty.length > 0) flushDirty(rt);
  for (let i = 0; i < due.length; i++) {
    const s = due[i];
    const node = s.exec.prog.nodes[s.node];
    const t = getEntity(world, s.targetId);
    if (t && node.spec.pulse) {
      const resolved = node.scales ? resolveScaledNodeForEntity(node, ownerOf(rt, s.exec), rt.ctx.rules.tickRate) : node;
      node.spec.pulse(rt, resolved, s, t);
    }
  }
  tickZones(rt);
  const delayed = world.fxDelayed;
  let k = 0;
  while (k < delayed.length && delayed[k].due <= world.tick) k++;
  if (k > 0) {
    for (let i = 0; i < k; i++) world.fxQueue.push(delayed[i]);
    delayed.splice(0, k);
  }
  drain(rt);
  flushDirty(rt);
}

/** Queues a node of a Program outside a cast, for tests and tools. */
export function queueNode(rt: Rt, x: Exec, node: number, c: FxCtx): void {
  enqueue(rt, x, node, c);
}
