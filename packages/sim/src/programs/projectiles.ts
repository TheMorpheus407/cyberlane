// Travelling skillshots and homing projectiles; what stops them is in interception.ts.
import type { Entity } from "../types.ts";
import { CC_GROUND, CC_ROOT, DISP_DASH, PROT_STASIS, PROT_UNTARGETABLE } from "../types.ts";
import { addEntity, getEntity, seenByTeam } from "../world/entity.ts";
import { lineClear } from "../world/grid.ts";
import { queryRadius } from "../world/spatial.ts";
import { MAX_UNIT_RADIUS, accepts, controllable, hitCtx, isUnit, liveUnit, run, ticksOf, unitsInCircle } from "./api.ts";
import { noteCatch } from "./charges.ts";
import { capUntil } from "./exec.ts";
import { stopsProjectile } from "./interception.ts";
import { displace, landingPoint } from "./move.ts";
import { addStatus, disabled } from "./status.ts";
import type { CNode, Exec, FxCtx, Rt, ShotObject } from "./types.ts";
import { FOREVER, childCtx } from "./types.ts";

/** Per-seat live projectile cap preventing unbounded entity-count DoS. */
export const MAX_PROJECTILES_PER_SEAT = 32;

function enforceSeatProjectileCap(rt: Rt, seat: number): void {
  if (seat < 0) return;
  const live: Entity[] = [];
  for (const e of rt.world.entities) {
    if (e.kind === "projectile" && !e.removed && e.obj !== null && e.obj.exec.seat === seat) live.push(e);
  }
  while (live.length >= MAX_PROJECTILES_PER_SEAT) {
    live.shift()!.removed = true;
  }
}

export interface ShotOptions {
  /** Metres per second. */
  speed: number;
  range: number;
  width: number;
  /** Units it may hit before it stops; 1 for a shot that stops at the first unit. */
  maxHits: number;
  /** Multiplier applied to `mul` after every unit hit. */
  falloff: number;
  /** Comes back to the owner after its range (hit.return), hitting up to `backHits` units at `backMul`. */
  returns: boolean;
  backHits: number;
  backMul: number;
  /** hit.bounce: extra targets the shot ricochets to and search radius. */
  bounces?: number;
  bounceRange?: number;
  /** hit.stick: delay in seconds before firing del.line's onEnd at the stuck unit's live position. */
  stickDelay?: number;
  stickNode?: number;
  /** mob.grapple: pulls the caster to the hit unit or wall. */
  grapple?: boolean;
  grappleTerrain?: boolean;
  grapplePullSpeed?: number;
}

/** Launches a travelling shot from the context's place along its direction. */
export function spawnShot(rt: Rt, x: Exec, n: CNode, c: FxCtx, o: ShotOptions): Entity {
  enforceSeatProjectileCap(rt, x.seat);
  const perTick = o.speed / rt.ctx.rules.tickRate;
  const e = addEntity(rt.world, "projectile", "program", x.team, c.x, c.y);
  e.radius = o.width / 2;
  e.speed = perTick;
  e.srcId = x.ownerId;
  const shot: ShotObject = {
    type: "shot",
    exec: x,
    node: n.idx,
    c: childCtx(c),
    vx: c.dx * perTick,
    vy: c.dy * perTick,
    speed: perTick,
    left: o.range,
    travelled: 0,
    hits: [],
    hitsLeft: o.maxHits,
    falloff: o.falloff,
    returning: false,
    returns: o.returns,
    backHits: o.backHits,
    backMul: o.backMul,
    ...(o.bounces !== undefined ? { bouncesLeft: o.bounces, bounceRange: o.bounceRange } : {}),
    ...(o.stickDelay !== undefined ? { stickDelay: o.stickDelay, stickNode: o.stickNode } : {}),
    ...(o.grapple ? { grapple: true, grappleTerrain: o.grappleTerrain === true, grapplePullSpeed: o.grapplePullSpeed ?? 32 } : {}),
  };
  shot.c.sx = c.x;
  shot.c.sy = c.y;
  e.obj = shot;
  return e;
}

/**
 * Launches a shot that follows a unit and cannot be walked out of (spec v3 section 7, homing). What is cast on a
 * body arrives (by decision): the shot has no range and no lifetime of its own. It ends when it hits, when
 * its target is gone (dead, removed, untargetable or in stasis when the shot would move), at a projectile
 * barrier, or with the borrowed copy that fired it.
 */
export function spawnHoming(rt: Rt, x: Exec, n: CNode, c: FxCtx, target: Entity, speed: number): Entity {
  enforceSeatProjectileCap(rt, x.seat);
  const e = addEntity(rt.world, "projectile", "homing", x.team, c.x, c.y);
  e.radius = 0.15;
  e.speed = speed / rt.ctx.rules.tickRate;
  e.srcId = x.ownerId;
  e.targetId = target.id;
  e.obj = { type: "homing", exec: x, node: n.idx, c: childCtx(c), until: capUntil(rt, x, FOREVER) };
  if (e.obj.until <= rt.world.tick) e.removed = true;
  return e;
}

function endShot(rt: Rt, p: Entity, shot: ShotObject): void {
  const node = shot.exec.prog.nodes[shot.node];
  const c = childCtx(shot.c);
  c.targetId = 0;
  c.x = p.x;
  c.y = p.y;
  c.dist = shot.travelled;
  run(rt, shot.exec, node, "onEnd", c);
  p.removed = true;
}

/**
 * A ricocheting shot (hit.bounce) has just hit `u`: it picks the nearest unit it has not hit within its bounce
 * range and flies at it, or ends. The leg to the picked unit is launched at a body, so it arrives:
 * the shot's entity carries the unit as its target and moveBounceLeg follows it.
 */
function bounceOn(rt: Rt, p: Entity, shot: ShotObject, u: Entity): void {
  const node = shot.exec.prog.nodes[shot.node];
  p.x = u.x;
  p.y = u.y;
  p.targetId = 0;
  if ((shot.bouncesLeft ?? 0) > 0 && (shot.bounceRange ?? 0) > 0) {
    const near = unitsInCircle(rt, u.x, u.y, shot.bounceRange!);
    let best: Entity | undefined;
    let bestD2 = Infinity;
    for (let j = 0; j < near.length; j++) {
      const candUnit = near[j];
      if (shot.hits.indexOf(candUnit.id) >= 0 || !accepts(shot.exec, node, candUnit)) continue;
      if (candUnit.team !== shot.exec.team && !seenByTeam(candUnit, shot.exec.team)) continue;
      const dx = candUnit.x - u.x;
      const dy = candUnit.y - u.y;
      const d2 = dx * dx + dy * dy;
      if (d2 < bestD2 || (d2 === bestD2 && best !== undefined && candUnit.id < best.id)) {
        best = candUnit;
        bestD2 = d2;
      }
    }
    if (best) {
      shot.bouncesLeft = (shot.bouncesLeft ?? 0) - 1;
      const dx = best.x - u.x;
      const dy = best.y - u.y;
      const dist = Math.sqrt(dx * dx + dy * dy);
      if (dist > 1e-6) {
        shot.vx = (dx / dist) * shot.speed;
        shot.vy = (dy / dist) * shot.speed;
      }
      shot.left = dist;
      p.targetId = best.id;
      return;
    }
  }
  endShot(rt, p, shot);
}

/**
 * Moves a ricocheting shot on its leg to the unit it picked. The leg follows that unit wherever it goes and hits
 * it alone: distance, terrain and other units on the way do not end it. It ends where it is (onEnd) when the
 * unit is gone (dead, removed, untargetable, in stasis, or no longer accepted), and a projectile barrier
 * destroys it like every Program shot.
 */
function moveBounceLeg(rt: Rt, p: Entity, shot: ShotObject): void {
  const node = shot.exec.prog.nodes[shot.node];
  const t = liveUnit(rt, p.targetId);
  if (!t || (t.prot & (PROT_UNTARGETABLE | PROT_STASIS)) !== 0 || !accepts(shot.exec, node, t)) {
    p.targetId = 0;
    endShot(rt, p, shot);
    return;
  }
  const dx = t.x - p.x;
  const dy = t.y - p.y;
  const d = Math.sqrt(dx * dx + dy * dy);
  const arrives = d - t.radius - p.radius <= shot.speed;
  const nx = arrives ? t.x : p.x + (dx / d) * shot.speed;
  const ny = arrives ? t.y : p.y + (dy / d) * shot.speed;
  if (stopsProjectile(rt.world, p.team, p.targetId, p.x, p.y, nx, ny, p.radius, 80)) {
    p.removed = true;
    return;
  }
  if (!arrives) {
    shot.vx = (dx / d) * shot.speed;
    shot.vy = (dy / d) * shot.speed;
    p.x = nx;
    p.y = ny;
    shot.travelled += shot.speed;
    shot.left = d - shot.speed;
    return;
  }
  const c = childCtx(shot.c);
  c.targetId = t.id;
  c.x = t.x;
  c.y = t.y;
  c.dist = shot.travelled + d;
  run(rt, shot.exec, node, "onHit", c);
  shot.hits.push(t.id);
  shot.c.mul *= shot.falloff;
  shot.hitsLeft--;
  shot.travelled = c.dist;
  bounceOn(rt, p, shot, t);
}

/**
 * Moves one travelling shot by one tick and resolves what it touches on the way: a swept circle against every
 * unit, nearest first, ties by id. Walls stop it.
 */
function moveShot(rt: Rt, p: Entity, shot: ShotObject): void {
  const world = rt.world;
  const node = shot.exec.prog.nodes[shot.node];
  if (p.targetId !== 0 && !shot.returning) {
    moveBounceLeg(rt, p, shot);
    return;
  }
  let vx = shot.vx;
  let vy = shot.vy;
  if (shot.returning) {
    const o = getEntity(world, shot.exec.ownerId);
    if (!o || !o.alive) {
      p.removed = true;
      return;
    }
    const dx = o.x - p.x;
    const dy = o.y - p.y;
    const d = Math.sqrt(dx * dx + dy * dy);
    if (d <= shot.speed + o.radius) {
      p.x = o.x;
      p.y = o.y;
      p.removed = true;
      noteCatch(rt, shot.exec.seat, shot.exec.prog.id);
      return;
    }
    vx = (dx / d) * shot.speed;
    vy = (dy / d) * shot.speed;
  }
  let step = shot.speed;
  let last = false;
  if (!shot.returning && step >= shot.left) {
    step = shot.left;
    last = true;
  }
  const f = shot.speed > 0 ? step / shot.speed : 0;
  const x0 = p.x;
  const y0 = p.y;
  let x1 = x0 + vx * f;
  let y1 = y0 + vy * f;
  let blocked = false;
  if (!lineClear(rt.ctx.grid, rt.ctx.grid.open, x0, y0, x1, y1)) {
    x1 = x0;
    y1 = y0;
    blocked = true;
  }
  if (!blocked && stopsProjectile(world, p.team, 0, x0, y0, x1, y1, p.radius, 80)) {
    p.removed = true;
    return;
  }
  const segX = x1 - x0;
  const segY = y1 - y0;
  const len2 = segX * segX + segY * segY;
  const reach = Math.sqrt(len2) / 2 + p.radius + MAX_UNIT_RADIUS;
  const found = queryRadius(world.spatial, (x0 + x1) / 2, (y0 + y1) / 2, reach, world.queryScratch);
  const cand: { e: Entity; t: number }[] = [];
  for (let i = 0; i < found.length; i++) {
    const u = found[i];
    if (!isUnit(u) || shot.hits.indexOf(u.id) >= 0 || !accepts(shot.exec, node, u)) continue;
    let t = len2 > 0 ? ((u.x - x0) * segX + (u.y - y0) * segY) / len2 : 0;
    t = Math.max(0, Math.min(1, t));
    const cx = x0 + segX * t - u.x;
    const cy = y0 + segY * t - u.y;
    const r = p.radius + u.radius;
    if (cx * cx + cy * cy <= r * r) cand.push({ e: u, t });
  }
  cand.sort((a, b) => a.t - b.t || a.e.id - b.e.id);
  for (let i = 0; i < cand.length; i++) {
    const u = cand[i].e;
    const c = childCtx(shot.c);
    c.targetId = u.id;
    c.x = u.x;
    c.y = u.y;
    c.dist = shot.travelled + Math.sqrt(len2) * cand[i].t;
    run(rt, shot.exec, node, "onHit", c);
    shot.hits.push(u.id);
    if (shot.grapple) {
      const o = getEntity(world, shot.exec.ownerId);
      if (o && o.alive && !disabled(o) && (o.cc & (CC_ROOT | CC_GROUND)) === 0) {
        const dx = u.x - o.x;
        const dy = u.y - o.y;
        const d = Math.sqrt(dx * dx + dy * dy);
        const travel = Math.max(0, d - o.radius - u.radius);
        if (d > 1e-6 && travel > 0.1) displace(rt, o, dx / d, dy / d, travel, shot.grapplePullSpeed ?? 32, DISP_DASH, u.id, true);
      }
      p.removed = true;
      return;
    }
    if ((shot.stickDelay ?? 0) > 0 && shot.stickNode !== undefined) {
      p.x = x0 + segX * cand[i].t;
      p.y = y0 + segY * cand[i].t;
      shot.travelled = c.dist;
      if (controllable(u)) {
        const d = ticksOf(rt, shot.stickDelay!);
        addStatus(rt, shot.exec, shot.exec.prog.nodes[shot.stickNode], u, "stick", { value: shot.node, ticks: d, interval: d, c });
        p.removed = true;
      } else {
        endShot(rt, p, shot);
      }
      return;
    }
    shot.c.mul *= shot.falloff;
    shot.hitsLeft--;
    if (shot.bouncesLeft !== undefined) {
      shot.travelled = c.dist;
      bounceOn(rt, p, shot, u);
      return;
    }
    if (shot.hitsLeft <= 0) {
      p.x = x0 + segX * cand[i].t;
      p.y = y0 + segY * cand[i].t;
      shot.travelled = c.dist;
      endShot(rt, p, shot);
      return;
    }
  }
  p.x = x1;
  p.y = y1;
  shot.travelled += Math.sqrt(len2);
  if (!shot.returning) shot.left -= step;
  if (blocked || (last && !shot.returns)) {
    if (blocked && shot.grapple && shot.grappleTerrain) {
      const o = getEntity(world, shot.exec.ownerId);
      if (o && o.alive && !disabled(o) && (o.cc & (CC_ROOT | CC_GROUND)) === 0) {
        const [lx, ly] = landingPoint(rt, o, x1, y1);
        const dx = lx - o.x;
        const dy = ly - o.y;
        const d = Math.sqrt(dx * dx + dy * dy);
        if (d > 0.2) displace(rt, o, dx / d, dy / d, d, shot.grapplePullSpeed ?? 32, DISP_DASH, 0, true);
      }
      p.removed = true;
      return;
    }
    endShot(rt, p, shot);
    return;
  }
  if (last) {
    shot.returning = true;
    shot.hits = [];
    shot.hitsLeft = shot.backHits;
    shot.c.mul = shot.backMul;
    shot.falloff = 1;
  }
}

function moveHoming(rt: Rt, p: Entity): void {
  const obj = p.obj;
  if (!obj || obj.type !== "homing") return;
  const t = liveUnit(rt, p.targetId);
  if (!t || (t.prot & (PROT_UNTARGETABLE | PROT_STASIS)) !== 0) {
    p.removed = true;
    return;
  }
  const dx = t.x - p.x;
  const dy = t.y - p.y;
  const d = Math.sqrt(dx * dx + dy * dy);
  const nx = d - t.radius <= p.speed ? t.x : p.x + (dx / d) * p.speed;
  const ny = d - t.radius <= p.speed ? t.y : p.y + (dy / d) * p.speed;
  if (stopsProjectile(rt.world, p.team, p.targetId, p.x, p.y, nx, ny, p.radius, 80)) {
    p.removed = true;
    return;
  }
  if (d - t.radius <= p.speed) {
    p.x = t.x;
    p.y = t.y;
    p.removed = true;
    const c = hitCtx(obj.c, t);
    c.dist = 0;
    run(rt, obj.exec, obj.exec.prog.nodes[obj.node], "effects", c);
  } else {
    p.x = nx;
    p.y = ny;
  }
}

/** Moves every Program shot by one tick. Runs right after the basic-attack projectiles. */
export function movePrograms(rt: Rt): void {
  const list = rt.world.entities;
  const n = list.length;
  for (let i = 0; i < n; i++) {
    const p = list[i];
    if (p.kind !== "projectile" || p.removed || p.obj === null) continue;
    if (p.obj.exec.expiresAt !== undefined && rt.world.tick >= p.obj.exec.expiresAt) {
      p.removed = true;
      continue;
    }
    if (p.obj.type === "shot") moveShot(rt, p, p.obj);
    else if (p.obj.type === "homing") moveHoming(rt, p);
  }
}
