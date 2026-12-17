// World zones, telegraphs, traps, barriers, portals, walls, pickups, smoke, brush, and summon/zone caps.
import type { Entity } from "../types.ts";
import { CC_GROUND, CC_HARD, PROT_STASIS } from "../types.ts";
import { addEntity, getEntity } from "../world/entity.ts";
import { accepts, controllable, hitCtx, run, runOnUnits, ticksOf, unitsInCircle } from "./api.ts";
import { capUntil, recordUsedLock } from "./exec.ts";
import type { Stops } from "./blocking.ts";
import { landingPoint, relocate } from "./move.ts";
import { addStatus, consumeSpellShield, findStatus, isCcImmune } from "./status.ts";
import type { CNode, Exec, FxCtx, Rt, ZoneObject } from "./types.ts";
import { childCtx } from "./types.ts";

/** Per-seat entity caps preventing unbounded entity-count DoS while allowing generous legitimate combos. */
export const MAX_ZONES_PER_SEAT = 36;
export const MAX_SUMMONS_PER_SEAT = 8;

function enforceSeatZoneCap(rt: Rt, seat: number): void {
  if (seat < 0) return;
  const live: Entity[] = [];
  for (const e of rt.world.entities) {
    if (e.kind === "zone" && !e.removed && e.obj !== null && e.obj.type === "zone" && !e.obj.exec.standing && e.obj.exec.seat === seat) live.push(e);
  }
  while (live.length >= MAX_ZONES_PER_SEAT) {
    live.shift()!.removed = true;
  }
}

/** Enforces both a per-node summon cap and the global per-seat summon cap, evicting oldest first. */
export function enforceSummonCap(rt: Rt, seat: number, progId: string, node: number, maxPerNode: number): void {
  const perNode: Entity[] = [];
  const perSeat: Entity[] = [];
  for (const e of rt.world.entities) {
    if (!e.isSummon || !e.alive || e.removed || e.obj === null || e.obj.type !== "summon") continue;
    if (e.obj.exec.seat !== seat) continue;
    perSeat.push(e);
    if (e.obj.exec.prog.id === progId && e.obj.node === node) perNode.push(e);
  }
  while (perNode.length >= maxPerNode) {
    const old = perNode.shift()!;
    old.alive = false;
    old.removed = true;
    const idx = perSeat.indexOf(old);
    if (idx >= 0) perSeat.splice(idx, 1);
  }
  while (perSeat.length >= MAX_SUMMONS_PER_SEAT) {
    const old = perSeat.shift()!;
    old.alive = false;
    old.removed = true;
  }
}

/** Enforces a per-node cap on live zones created by `(seat, progId, node)`, evicting oldest first. */
export function enforceZoneCap(rt: Rt, seat: number, progId: string, node: number, maxKeep: number): void {
  const live = zonesOfNode(rt, seat, progId, node);
  for (let i = 0; i + maxKeep < live.length; i++) live[i].removed = true;
}

const SEQUENTIAL_MULTI_ANCESTORS = new Set(["del.line", "del.chain", "del.split"]);

function hasSequentialMultiAncestor(prog: Exec["prog"], nodeIdx: number): boolean {
  let p = prog.nodes[nodeIdx]?.parent ?? -1;
  while (p >= 0) {
    const nd = prog.nodes[p];
    if (nd.block === "del.delay") return false;
    if (SEQUENTIAL_MULTI_ANCESTORS.has(nd.block)) return true;
    p = nd.parent;
  }
  return false;
}

/**
 * Prevents a multi-target delivery (e.g. `del.circle[wld.zone]` or `del.line(hit.pierce)[wld.zone]`) from
 * fanning out N stacked world objects or summons from a single activation.
 */
export function claimSingleSpawn(rt: Rt, x: Exec, n: CNode, c: FxCtx): boolean {
  if (c.hold) return true;
  const crossTick = hasSequentialMultiAncestor(x.prog, n.idx);
  const key = crossTick ? `spawn:${x.prog.id}:${n.idx}` : `spawn:${x.prog.id}:${n.idx}:${rt.world.tick}`;
  if (x.act.used[key]) return false;
  x.act.used[key] = 1;
  return true;
}

export interface ZoneOptions {
  mode: "zone" | "telegraph" | "trap" | "barrier" | "portal" | "wall" | "pickup" | "smoke" | "brush" | "time_stop";
  radius: number;
  /** Ticks it lives. */
  ticks: number;
  /** Ticks until the first pulse (zone), the hit (telegraph) or until it is armed (trap). */
  first: number;
  /** Ticks between pulses of a zone. */
  interval: number;
  followId: number;
  revealRange: number;
  /** Barriers: projectile damage capacity. Destructible walls/traps: Integrity HP (0 = indestructible). */
  hp?: number;
  /** Portals: linked destination coordinates and whether both teams can enter. */
  destX?: number;
  destY?: number;
  bothTeams?: boolean;
  /** Pickups: who may collect ("self" | "ally" | "any"). */
  pickupWho?: "self" | "ally" | "any";
  /** Walls: whose movement and whose projectiles the object stops. */
  stopsMove?: Stops;
  stopsShots?: Stops;
}

export function spawnZone(rt: Rt, x: Exec, n: CNode, c: FxCtx, o: ZoneOptions): Entity {
  if (!x.standing) enforceSeatZoneCap(rt, x.seat);
  const world = rt.world;
  const e = addEntity(world, "zone", o.mode, x.team, c.x, c.y);
  e.radius = o.radius;
  e.srcId = x.ownerId;
  if ((o.mode === "wall" || o.mode === "trap") && o.hp !== undefined && o.hp > 0) {
    e.maxHp = o.hp;
    e.hp = o.hp;
  }
  const until = capUntil(rt, x, o.ticks);
  const zone: ZoneObject = {
    type: "zone",
    mode: o.mode,
    exec: x,
    node: n.idx,
    c: childCtx(c),
    until,
    next: world.tick + o.first,
    interval: o.interval,
    followId: o.followId,
    revealRange: o.revealRange,
    ...(o.hp !== undefined && o.hp > 0 ? { hp: o.hp } : {}),
    ...(o.destX !== undefined && o.destY !== undefined ? { destX: o.destX, destY: o.destY, bothTeams: o.bothTeams === true } : {}),
    ...(o.pickupWho !== undefined ? { pickupWho: o.pickupWho } : {}),
    ...(o.mode === "wall" ? { stopsMove: o.stopsMove ?? "all", stopsShots: o.stopsShots ?? "none" } : {}),
    ...(o.mode === "barrier" ? { stopsMove: "none" as const, stopsShots: "enemy" as const } : {}),
  };
  zone.c.targetId = 0;
  e.obj = zone;
  if (until <= world.tick) {
    e.removed = true;
    return e;
  }
  if (o.mode === "barrier") world.barriers.push(e);
  else if (o.mode === "wall") world.tempWalls.push(e);
  else if (o.mode === "smoke") world.smokes.push(e);
  else if (o.mode === "brush") world.brushes.push(e);
  return e;
}

/** Zones of an execution (to end a toggle or an always-on passive). */
export function removeZonesOf(rt: Rt, x: Exec): void {
  for (const e of rt.world.entities) {
    if (e.kind === "zone" && e.obj !== null && e.obj.exec === x) e.removed = true;
    // Sensors (wld.sensor) belong to their always-on part like an aura does.
    if (e.kind === "sensor" && e.obj !== null && e.obj.exec === x) {
      e.removed = true;
      e.alive = false;
    }
  }
}

/** Number of live zones created by a node of a Program of a player, oldest first. */
export function zonesOfNode(rt: Rt, seat: number, programId: string, node: number): Entity[] {
  const out: Entity[] = [];
  for (const e of rt.world.entities) {
    if (e.kind !== "zone" || e.removed || e.obj === null) continue;
    if (e.obj.exec.seat === seat && e.obj.exec.prog.id === programId && e.obj.node === node) out.push(e);
  }
  return out;
}

function tickZone(rt: Rt, e: Entity, z: ZoneObject): void {
  const world = rt.world;
  if (z.followId !== 0) {
    const f = getEntity(world, z.followId);
    if (!f || !f.alive || f.removed) {
      e.removed = true;
      return;
    }
    e.x = f.x;
    e.y = f.y;
  }
  if (world.tick >= z.until) {
    e.removed = true;
    return;
  }
  if (z.mode === "barrier" || z.mode === "wall" || z.mode === "smoke" || z.mode === "brush") return;
  if (z.mode === "time_stop") {
    if (world.tick < z.next) return;
    z.next += z.interval;
    const node = z.exec.prog.nodes[z.node];
    const units = unitsInCircle(rt, e.x, e.y, e.radius);
    const freezeAllies = z.bothTeams === true;
    for (let i = 0; i < units.length; i++) {
      const u = units[i];
      if (!u.alive || !controllable(u) || u.id === z.exec.ownerId) continue;
      if (u.team === e.team) {
        if (!freezeAllies) continue;
        addStatus(rt, z.exec, node, u, "stasis", { value: 1, ticks: z.interval + 2 });
      } else {
        if (isCcImmune(u)) continue;
        if (z.blocked && z.blocked.indexOf(u.id) >= 0) continue;
        if (consumeSpellShield(rt, u, z.exec)) {
          (z.blocked ??= []).push(u.id);
          continue;
        }
        addStatus(rt, z.exec, node, u, "time_stop", { value: 1, ticks: z.interval + 2 });
      }
    }
    return;
  }
  if (z.mode === "pickup") {
    if (world.tick < z.next) return;
    const node = z.exec.prog.nodes[z.node];
    const units = unitsInCircle(rt, e.x, e.y, e.radius);
    const who = z.pickupWho ?? "ally";
    for (let i = 0; i < units.length; i++) {
      const u = units[i];
      if (u.kind !== "operative" || !u.alive) continue;
      if (who === "self" && u.id !== z.exec.ownerId) continue;
      if (who === "ally" && u.team !== e.team) continue;
      const c = hitCtx(z.c, u);
      c.x = e.x;
      c.y = e.y;
      run(rt, z.exec, node, "onPickup", c);
      e.removed = true;
      return;
    }
    return;
  }
  if (z.mode === "portal") {
    if (z.destX === undefined || z.destY === undefined || world.tick < z.next) return;
    const node = z.exec.prog.nodes[z.node];
    const units = unitsInCircle(rt, e.x, e.y, e.radius);
    for (let i = 0; i < units.length; i++) {
      const u = units[i];
      if (u.kind !== "operative" || !u.alive) continue;
      if (!z.bothTeams && u.team !== e.team) continue;
      if ((u.cc & (CC_GROUND | CC_HARD)) !== 0 || (u.prot & PROT_STASIS) !== 0) continue;
      if (findStatus(rt, u.id, "portal_cd")) continue;
      const [lx, ly] = landingPoint(rt, u, z.destX, z.destY);
      relocate(rt, u, lx, ly);
      addStatus(rt, z.exec, node, u, "portal_cd", { value: 1, ticks: ticksOf(rt, 2), key: "portal_cd" });
    }
    return;
  }
  if (world.tick < z.next) return;
  const node = z.exec.prog.nodes[z.node];
  const c = childCtx(z.c);
  c.x = e.x;
  c.y = e.y;
  const units = unitsInCircle(rt, e.x, e.y, e.radius);
  if (z.mode === "zone") {
    z.next += z.interval;
    let pulseExec = z.exec;
    if (z.exec.standing) {
      const ownerPlayer = world.players[z.exec.seat];
      pulseExec = {
        id: world.nextExecId++,
        seat: z.exec.seat,
        team: z.exec.team,
        ownerId: z.exec.ownerId,
        prog: z.exec.prog,
        kind: z.exec.kind,
        standing: false,
        act: { id: world.nextExecId++, used: {} },
        augments: ownerPlayer ? { ...ownerPlayer.build.augments } : { ...z.exec.augments },
        ...(z.exec.granted ? { granted: true } : {}),
      };
      if (ownerPlayer && !z.exec.granted) {
        for (let i = 0; i < units.length; i++) {
          if (accepts(pulseExec, node, units[i])) {
            recordUsedLock(rt, ownerPlayer, z.exec.prog);
            break;
          }
        }
      }
    }
    runOnUnits(rt, pulseExec, node, "effects", c, units);
  } else if (z.mode === "telegraph") {
    runOnUnits(rt, z.exec, node, "effects", c, units);
    run(rt, z.exec, node, "atPoint", c);
    e.removed = true;
  } else {
    // A trap goes off on the first accepted unit that touches it (lowest id if several arrive together).
    for (let i = 0; i < units.length; i++) {
      if (!accepts(z.exec, node, units[i])) continue;
      run(rt, z.exec, node, "onTrigger", hitCtx(c, units[i]));
      e.removed = true;
      return;
    }
  }
}

/** One step for every zone, in id order. */
export function tickZones(rt: Rt): void {
  const list = rt.world.entities;
  const n = list.length;
  for (let i = 0; i < n; i++) {
    const e = list[i];
    if (e.kind === "zone" && !e.removed && e.obj !== null && e.obj.type === "zone") tickZone(rt, e, e.obj);
  }
}
