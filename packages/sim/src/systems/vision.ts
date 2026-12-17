// Vision per team. Sources are a team's living Operatives, Drones and structures. A team sees an entity if one
// of its sources has it within vision range and in line of sight on the grid. A unit standing in a cover patch
// is seen only by sources standing in the same patch. Projectiles, pickups and zones are never hidden by cover.
//
// Programs add two things on top (M3): a unit under a reveal status is seen by the revealing team whatever fog
// and cover say, and a hidden trap is seen by the other team only from within its reveal range.
import type { MatchContext } from "../context.ts";
import type { Entity, World } from "../types.ts";
import { getEntity, grantAlias, grantDisguiseAlias, isDisguisedFrom, seenByTeam } from "../world/entity.ts";
import type { Grid } from "../world/grid.ts";
import { coverAt, lineClear } from "../world/grid.ts";
import { bucketCol, bucketRow } from "../world/spatial.ts";
import { inRelaySight } from "./objectives.ts";

function hidesInCover(e: Entity): boolean {
  return e.kind === "operative" || e.kind === "drone" || e.kind === "neutral";
}

/** True while an Operative's attack or cast keeps cover from hiding it (spec v3 section 7, concealment). */
export function exposedByAct(world: World, e: Entity): boolean {
  return world.tick <= e.exposedUntil;
}

/** The cover patch that hides `e` right now, or -1: none, a kind cover does not hide, or exposed by an act. */
function hidingCover(world: World, e: Entity): number {
  return hidesInCover(e) && !exposedByAct(world, e) ? e.coverId : -1;
}

/**
 * True when an Operative is concealed from the other team right now: no source of the other team sees it, and it
 * is stealthed or camouflaged, or it stands in cover or smoke and did not just attack or cast. Its own team is told
 * this (the "hidden" display); that tells them that some enemy sees the Operative, never which source or where
 * (spec v3 section 7, concealment).
 */
export function hiddenFromEnemies(world: World, e: Entity): boolean {
  if (e.kind !== "operative" || !e.alive || e.removed) return false;
  const enemyBit = e.team === 0 ? 2 : e.team === 1 ? 1 : 0;
  if (enemyBit === 0 || (e.seenBy & enemyBit) !== 0) return false;
  // Acting ends stealth by itself (statusHooks.ts); stealth bought by the act itself hides from its start.
  if (e.stealth > 0) return true;
  if (exposedByAct(world, e)) return false;
  if (e.coverId !== -1) return true;
  for (const sm of world.smokes) {
    if (!sm.alive || sm.removed) continue;
    const dx = e.x - sm.x;
    const dy = e.y - sm.y;
    if (dx * dx + dy * dy <= sm.radius * sm.radius) return true;
  }
  return false;
}

function readsCover(kind: string): boolean {
  return kind === "operative" || kind === "drone" || kind === "neutral" || kind === "sensor";
}

/**
 * The one rule by which a vision source sees a point: within its radius, the point not in a cover patch other than
 * the source's own, and line of sight over the wall grid. `targetCover` is the cover patch of what stands at the
 * point (-1 for none or for things cover does not hide). Pure, so that a client draws its fog by the same rule.
 */
export function sourceSees(grid: Grid, sx: number, sy: number, radius: number, sourceCover: number, x: number, y: number, targetCover: number): boolean {
  const dx = sx - x;
  const dy = sy - y;
  if (dx * dx + dy * dy > radius * radius) return false;
  if (targetCover !== -1 && sourceCover !== targetCover) return false;
  return lineClear(grid, grid.open, sx, sy, x, y);
}

/** Cover patch an entity counts as standing in for vision: living units and remote eyes (`sensor`) read cover. */
export function visionCover(grid: Grid, kind: string, alive: boolean, x: number, y: number): number {
  return readsCover(kind) && alive ? coverAt(grid, x, y) : -1;
}

function maxVision(ctx: MatchContext): number {
  return ctx.visionReach;
}

function blockedBySmoke(smokes: readonly Entity[], sx: number, sy: number, tx: number, ty: number): boolean {
  const segX = tx - sx;
  const segY = ty - sy;
  const len2 = segX * segX + segY * segY;
  for (let i = 0; i < smokes.length; i++) {
    const sm = smokes[i];
    const r2 = sm.radius * sm.radius;
    const sdx = sx - sm.x;
    const sdy = sy - sm.y;
    const tdx = tx - sm.x;
    const tdy = ty - sm.y;
    // Two units inside the same smoke cloud can still see each other.
    if (sdx * sdx + sdy * sdy <= r2 && tdx * tdx + tdy * tdy <= r2) continue;
    let t = len2 > 0 ? ((sm.x - sx) * segX + (sm.y - sy) * segY) / len2 : 0;
    t = Math.max(0, Math.min(1, t));
    const cx = sx + segX * t - sm.x;
    const cy = sy + segY * t - sm.y;
    if (cx * cx + cy * cy <= r2) return true;
  }
  return false;
}

function inAnySmoke(smokes: readonly Entity[], x: number, y: number): boolean {
  for (let i = 0; i < smokes.length; i++) {
    const sm = smokes[i];
    const dx = x - sm.x;
    const dy = y - sm.y;
    if (dx * dx + dy * dy <= sm.radius * sm.radius) return true;
  }
  return false;
}

/**
 * True if any vision source of `team` sees the point occupied by `e`. Uses the spatial index of bodies.
 * With `within` above 0 the source must also stand that close (hidden traps).
 */
export function teamSees(ctx: MatchContext, world: World, team: number, e: Entity, reach: number, within = 0, smokes: readonly Entity[] = []): boolean {
  const index = world.spatial;
  const grid = ctx.grid;
  const cover = hidingCover(world, e);
  // A unit that just attacked or cast is not hidden by smoke either (spec v3 section 7, concealment).
  const smokeHides = smokes.length > 0 && e.kind !== "zone" && !exposedByAct(world, e);
  const c0 = bucketCol(index, e.x - reach);
  const c1 = bucketCol(index, e.x + reach);
  const r0 = bucketRow(index, e.y - reach);
  const r1 = bucketRow(index, e.y + reach);
  for (let r = r0; r <= r1; r++) {
    for (let c = c0; c <= c1; c++) {
      const bucket = index.buckets[r * index.cols + c];
      const count = index.counts[r * index.cols + c];
      for (let i = 0; i < count; i++) {
        const s = bucket[i];
        if (s.team !== team || s.vision <= 0 || !s.alive || s.removed) continue;
        const dx = s.x - e.x;
        const dy = s.y - e.y;
        const d2 = dx * dx + dy * dy;
        // Sensors (s.detects) and vis.true_sight see stealth, camouflage, cover, smoke and hidden traps; structures reveal stealth/camouflage.
        const detectsAll = s.detects || (s.trueSight > 0 && d2 <= s.trueSight * s.trueSight);
        const seesStealth = detectsAll || s.kind === "structure";
        if (e.stealth === 2 && !seesStealth) continue;
        if (e.stealth === 1 && !seesStealth && (s.kind !== "operative" || d2 > e.stealthRadius * e.stealthRadius)) continue;
        if (within > 0 && !detectsAll && d2 > within * within) continue;
        if (smokeHides && !detectsAll && blockedBySmoke(smokes, s.x, s.y, e.x, e.y)) continue;
        if (sourceSees(grid, s.x, s.y, s.vision, detectsAll ? cover : s.coverId, e.x, e.y, cover)) return true;
      }
    }
  }
  return false;
}

function collectVisionZones(world: World): { smokes: Entity[]; brushes: Entity[] } {
  const smokes: Entity[] = [];
  const brushes: Entity[] = [];
  const ws = world.smokes;
  for (let i = 0; i < ws.length; i++) {
    const z = ws[i];
    if (z.alive && !z.removed) smokes.push(z);
  }
  const wb = world.brushes;
  for (let i = 0; i < wb.length; i++) {
    const z = wb[i];
    if (z.alive && !z.removed) brushes.push(z);
  }
  return { smokes, brushes };
}

function updateEntityCover(grid: Grid, tick: number, e: Entity, brushes: readonly Entity[]): void {
  let cover = visionCover(grid, e.kind, e.alive, e.x, e.y);
  if (cover === -1 && e.alive && readsCover(e.kind) && brushes.length > 0) {
    for (let b = 0; b < brushes.length; b++) {
      const br = brushes[b];
      const dx = e.x - br.x;
      const dy = e.y - br.y;
      if (dx * dx + dy * dy <= br.radius * br.radius) {
        cover = 10000 + br.id;
        break;
      }
    }
  }
  if (cover !== e.coverId) {
    e.coverId = cover;
    e.coverSince = tick;
  }
}

function attachedOwnerId(e: Entity): number {
  const o = e.obj;
  if (o === null) return 0;
  if (e.kind === "zone" && o.type === "zone" && o.followId !== 0) return o.followId;
  if (e.kind === "sensor" && o.type === "sensor") return e.srcId;
  return 0;
}

function rawSeenBits(ctx: MatchContext, world: World, e: Entity, reach: number, smokes: readonly Entity[], relayOwner: number): number {
  let bits = e.team === 0 ? 1 : e.team === 1 ? 2 : 0;
  if (!e.alive || e.removed) return bits;
  const within = e.obj !== null && e.obj.type === "zone" ? e.obj.revealRange : 0;
  const revealed = e.revealed;
  const smoked = smokes.length > 0 && e.kind !== "zone" && !exposedByAct(world, e) && inAnySmoke(smokes, e.x, e.y);
  const relay =
    relayOwner >= 0 && e.team !== relayOwner && within === 0 && e.stealth === 0 && !smoked && hidingCover(world, e) === -1 && inRelaySight(ctx, e.x, e.y)
      ? 1 << relayOwner
      : 0;
  if (e.team !== 0 && (((revealed | relay) & 1) !== 0 || teamSees(ctx, world, 0, e, reach, within, smokes))) bits |= 1;
  if (e.team !== 1 && (((revealed | relay) & 2) !== 0 || teamSees(ctx, world, 1, e, reach, within, smokes))) bits |= 2;
  return bits;
}

function maskAttachedBits(world: World, e: Entity, bits: number): number {
  const ownerId = attachedOwnerId(e);
  if (ownerId === 0) return bits;
  const owner = getEntity(world, ownerId);
  const ownBit = e.team === 0 ? 1 : e.team === 1 ? 2 : 0;
  if (!owner || !owner.alive || owner.removed) return bits & ownBit;
  let masked = bits;
  for (let t = 0; t < 2; t++) {
    if (e.team === t) continue;
    if (!seenByTeam(owner, t) || isDisguisedFrom(owner, t)) masked &= ~(1 << t);
  }
  return masked;
}

function ensureTeamAliases(world: World, e: Entity): void {
  if (!e.alive || e.removed) return;
  if (e.team !== 0 && (e.seenBy & 1) !== 0) {
    if (e.alias[0] === 0) grantAlias(world, e, 0);
    if (isDisguisedFrom(e, 0) && e.disguiseAlias[0] === 0) grantDisguiseAlias(world, e, 0);
  }
  if (e.team !== 1 && (e.seenBy & 2) !== 0) {
    if (e.alias[1] === 0) grantAlias(world, e, 1);
    if (isDisguisedFrom(e, 1) && e.disguiseAlias[1] === 0) grantDisguiseAlias(world, e, 1);
  }
}

/**
 * Recomputes `coverId` and `seenBy` for a single relocated entity immediately so same-tick events (`emitHeal`,
 * automatic targeting, attached zones) reflect post-relocation visibility rather than stale pre-teleport bits.
 */
export function refreshEntityVision(ctx: MatchContext, world: World, e: Entity): void {
  const { smokes, brushes } = collectVisionZones(world);
  updateEntityCover(ctx.grid, world.tick, e, brushes);
  const reach = maxVision(ctx);
  e.seenBy = rawSeenBits(ctx, world, e, reach, smokes, world.relay.owner);
  e.seenBy = maskAttachedBits(world, e, e.seenBy);
  ensureTeamAliases(world, e);
  // Keep any following zones or orbiting sensors attached to `e` consistent with `e`'s new visibility.
  const list = world.entities;
  for (let i = 0; i < list.length; i++) {
    const a = list[i];
    if (a.removed || attachedOwnerId(a) !== e.id) continue;
    a.seenBy = maskAttachedBits(world, a, rawSeenBits(ctx, world, a, reach, smokes, world.relay.owner));
    ensureTeamAliases(world, a);
  }
}

/**
 * Recomputes `seenBy` for every entity from the positions at the end of the tick, and hands out a team's handle
 * for an entity the first time that team sees it. Expects the spatial index to be current.
 */
export function updateVision(ctx: MatchContext, world: World): void {
  const grid = ctx.grid;
  const list = world.entities;
  const reach = maxVision(ctx);
  const { smokes, brushes } = collectVisionZones(world);
  for (let i = 0; i < list.length; i++) updateEntityCover(grid, world.tick, list[i], brushes);
  // The Relay (M5): its holder sees everything that stands in the trench area and is not hidden. Cover, stealth
  // and smoke hide from it as they do from any source outside the patch, and it does not reveal hidden traps.
  const relayOwner = world.relay.owner;
  for (let i = 0; i < list.length; i++) {
    const e = list[i];
    e.seenBy = rawSeenBits(ctx, world, e, reach, smokes, relayOwner);
  }
  // Mask attached world objects (following auras, orbiting sensors) to their owner's visibility and disguise state
  // BEFORE granting enemy aliases so hidden attached objects never advance the opponent's handle counter.
  for (let i = 0; i < list.length; i++) {
    const e = list[i];
    e.seenBy = maskAttachedBits(world, e, e.seenBy);
    ensureTeamAliases(world, e);
  }
}
