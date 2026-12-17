// Fog-filtered per-entity and per-zone view serialization, including disguise/illusion masking and attackCharge privacy.
import type { DroneType } from "../content/data.ts";
import type { MatchContext } from "../context.ts";
import type { ProgramState } from "../programs/types.ts";
import { FOREVER } from "../programs/types.ts";
import type { Entity, World } from "../types.ts";
import { CC_BREAK, CC_HARD, CC_ROOT, DISP_PUSH, PROT_STASIS } from "../types.ts";
import { hiddenFromEnemies } from "../systems/vision.ts";
import { displayAlias, getEntity, isDisguisedFrom, seenByTeam } from "../world/entity.ts";
import type { BuffView, CastingView, EffectView, EntityView, ViewTeam, ZoneView } from "./types.ts";

function viewTeam(team: number): ViewTeam {
  return team === 0 ? "A" : team === 1 ? "B" : "N";
}

/** Handle of entity `id` for `team`, or null if the team does not see it right now. */
export function visibleAlias(world: World, team: 0 | 1, id: number): number | null {
  const t = getEntity(world, id);
  return t && !t.removed && seenByTeam(t, team) ? displayAlias(t, team) : null;
}

/** Handle of a Program or object owner for `team`, suppressing disguised Operatives so no Drone alias claims a Program. */
function visibleProgramSource(world: World, team: 0 | 1, id: number): number | null {
  const t = getEntity(world, id);
  if (!t || t.removed || !seenByTeam(t, team) || isDisguisedFrom(t, team)) return null;
  return displayAlias(t, team);
}

/** Map lane id whose Drone route passes nearest to `(x, y)` for `team`. */
function nearestLaneId(ctx: MatchContext, team: 0 | 1, x: number, y: number): string | null {
  const routes = ctx.routes[team];
  if (!routes || routes.length === 0) return null;
  let bestLane = 0;
  let bestD2 = Infinity;
  for (let l = 0; l < routes.length; l++) {
    const r = routes[l];
    for (let i = 0; i < r.length; i += 2) {
      const dx = r[i] - x;
      const dy = r[i + 1] - y;
      const d2 = dx * dx + dy * dy;
      if (d2 < bestD2) {
        bestD2 = d2;
        bestLane = l;
      }
    }
  }
  return ctx.laneIds[bestLane] ?? null;
}

function programChargeOf(list: ProgramState[], own: boolean): number {
  let max = 0;
  for (let i = 0; i < list.length; i++) {
    const ps = list[i];
    const trig = ps.prog.trigger;
    if (trig === null) continue;
    let v = 0;
    if (trig.block === "trg.on_attack_hit") {
      const every = trig.p.every as number;
      if (ps.prog.maxCharges > 0) {
        if (ps.charges < 1) v = own ? Math.max(0, Math.min(1, ps.fill)) : 0;
        else v = every > 1 ? (ps.nth >= every - 1 ? 1 : own ? Math.min(1, ps.nth / (every - 1)) : 0) : 1;
      } else if (every > 1) {
        v = ps.nth >= every - 1 ? 1 : own ? Math.min(1, ps.nth / (every - 1)) : 0;
      }
    } else if (trig.block === "trg.chance" && trig.p.on === "attack") {
      if (ps.prog.maxCharges > 0 && ps.charges < 1) {
        v = own ? Math.max(0, Math.min(1, ps.fill)) : 0;
      } else {
        const pct = trig.p.pct as number;
        const primed = ps.procAcc + pct >= 1 - 1e-9;
        v = primed ? 1 : own ? Math.max(0, Math.min(1, ps.procAcc / Math.max(1e-6, 1 - pct))) : 0;
      }
    }
    if (v > max) max = v;
  }
  return max;
}

/**
 * Weapon-charge indicator for an Operative. The owning team sees continuous 0..1 progress; visible enemies see
 * strictly binary primed state (1 when an empowered or charged attack will fire on the next attack, 0 otherwise)
 * so private Program `fill` and `charges` never leak.
 */
function attackChargeOf(world: World, e: Entity, own: boolean): number {
  if (e.kind !== "operative" || e.seat < 0) return 0;
  if (e.statusCount > 0) {
    for (let i = 0; i < world.statuses.length; i++) {
      const s = world.statuses[i];
      if (s.targetId === e.id && s.kind === "empower" && s.value >= 1 && world.tick < s.until) return 1;
    }
  }
  if ((e.cc & CC_BREAK) !== 0) return 0;
  const p = world.players[e.seat];
  if (!p) return 0;
  const ownCharge = p.programs.length > 0 ? programChargeOf(p.programs, own) : 0;
  const grantedCharge = p.granted.length > 0 ? programChargeOf(p.granted, own) : 0;
  return ownCharge > grantedCharge ? ownCharge : grantedCharge;
}

/**
 * Statuses on a unit as `team` may see them. A stack's name is given only if the stack belongs to the viewing
 * team or its owner is seen (decision taken in the M2/M3 merge).
 */
export function effectsOf(world: World, e: Entity, team: 0 | 1): EffectView[] {
  if (e.statusCount === 0) return [];
  const out: EffectView[] = [];
  for (const s of world.statuses) {
    if (s.targetId !== e.id) continue;
    let name = "";
    let value = s.value;
    if (s.kind === "buff" || s.kind === "debuff") name = s.stat;
    else if (s.kind === "stack") {
      const owner = getEntity(world, s.exec.ownerId);
      if (s.exec.team === team || (owner !== undefined && !owner.removed && seenByTeam(owner, team))) name = s.key.slice(s.key.lastIndexOf(":") + 1);
    } else if (s.kind === "dot" || s.kind === "hot") value = 0;
    out.push({
      kind: s.kind,
      name,
      value,
      ticksLeft: s.until >= FOREVER ? null : Math.max(0, s.until - world.tick),
      hostile: s.exec.team !== e.team,
    });
  }
  return out;
}

export function castingOf(world: World, e: Entity): CastingView | null {
  if (e.seat < 0) return null;
  const p = world.players[e.seat];
  if (p.casting !== null) {
    const point = p.casting.ps.prog.aims[Math.min(p.casting.stage, p.casting.ps.prog.aims.length - 1)].kind === "point";
    return {
      program: p.casting.ps.prog.id,
      kind: "windup",
      ticksLeft: Math.max(0, p.casting.endTick - world.tick),
      x: point ? p.casting.c.ax : null,
      y: point ? p.casting.c.ay : null,
    };
  }
  if (p.channel !== null) {
    return { program: p.channel.ps.prog.id, kind: "channel", ticksLeft: Math.max(0, p.channel.endTick - world.tick), x: null, y: null };
  }
  return null;
}

export function isDisabled(e: Entity): boolean {
  return (e.cc & CC_HARD) !== 0 || (e.prot & PROT_STASIS) !== 0 || (e.dispTicks > 0 && e.dispKind === DISP_PUSH);
}

/** M5: the buffs an Operative holds. They are seen with their holder, like statuses. */
export function buffsOf(world: World, e: Entity): BuffView[] {
  if (e.seat < 0) return [];
  const held = world.players[e.seat].buffs;
  if (held.length === 0) return [];
  return held.map((b) => ({ name: b.name, ticksLeft: Math.max(0, b.until - world.tick) }));
}

/** M5: what a pickup would give: the rest of a dropped buff, or the full length of a camp's fresh drop. */
function pickupBuff(ctx: MatchContext, world: World, p: Entity): BuffView {
  const ticksLeft = p.buffUntil > 0 ? Math.max(0, p.buffUntil - world.tick) : (ctx.rules.buffTicks[p.subtype] ?? 0);
  return { name: p.subtype, ticksLeft };
}

/** Vision radius of a unit as a source, as `systems/vision.ts` uses it: living bodies with a vision range. */
export function visionOf(e: Entity): number {
  if (!e.alive || e.removed || e.kind === "projectile" || e.kind === "pickup" || e.kind === "zone") return 0;
  return e.vision;
}

export function entityView(ctx: MatchContext, world: World, team: 0 | 1, e: Entity): EntityView {
  const own = e.team === team;
  const disguised = isDisguisedFrom(e, team);
  const hideIntent = e.kind === "operative" && !own;
  const hz = ctx.rules.tickRate;
  const o = e.obj;
  const sourceId = e.kind === "projectile" || e.kind === "sensor" ? visibleProgramSource(world, team, e.srcId) : null;
  if (disguised) {
    const droneRule = ctx.rules.drones.types[e.disguise as DroneType] ?? ctx.rules.drones.types.melee;
    const growth = ctx.rules.drones.growthPerMinute > 0 ? 1 + ctx.rules.drones.growthPerMinute * (world.tick / (60 * hz)) : 1;
    const fakeMax = Math.round(droneRule.maxHp * growth);
    const fakeHp = Math.max(1, Math.min(fakeMax, Math.round((e.hp / Math.max(1, e.maxHp)) * fakeMax)));
    return {
      buffs: [],
      expiresIn: 0,
      detects: false,
      attackCharge: 0,
      id: displayAlias(e, team),
      kind: "drone",
      subtype: e.disguise,
      team: viewTeam(e.team),
      x: e.x,
      y: e.y,
      radius: droneRule.radius,
      integrity: fakeHp,
      maxIntegrity: fakeMax,
      seat: -1,
      lane: nearestLaneId(ctx, e.team === 1 ? 1 : 0, e.x, e.y),
      targetId: null,
      sourceId: null,
      inert: false,
      shield: 0,
      moveSpeed: e.speed * hz,
      effects: [],
      disabled: isDisabled(e),
      rooted: (e.cc & CC_ROOT) !== 0,
      casting: null,
      vx: 0,
      vy: 0,
      rangeLeft: 0,
      program: null,
      vision: 0,
      hidden: false,
    };
  }
  // Holographic illusions (`wld.decoy`, `wld.clone`) present to enemies strictly from their spawn-time snapshot
  // (never live-reading mutable owner state in fog), while allies always see them as summons.
  if (!own && e.kind === "drone" && (e.subtype === "decoy" || e.subtype === "clone")) {
    const ill = e.obj && e.obj.type === "summon" ? e.obj.illusion : undefined;
    if (ill) {
      const fakeMax = ill.maxHp;
      const fakeHp = Math.max(1, Math.min(fakeMax, Math.round(ill.hpFrac * (e.hp / Math.max(1, e.maxHp)) * fakeMax)));
      const buffs: { name: string; ticksLeft: number }[] = [];
      for (let i = 0; i < ill.buffs.length; i++) {
        const b = ill.buffs[i];
        if (b.until > world.tick) buffs.push({ name: b.name, ticksLeft: b.until - world.tick });
      }
      return {
        buffs,
        expiresIn: 0,
        detects: false,
        attackCharge: 0,
        id: e.alias[team],
        kind: "operative",
        subtype: "operative",
        team: viewTeam(e.team),
        x: e.x,
        y: e.y,
        radius: ill.radius,
        integrity: fakeHp,
        maxIntegrity: fakeMax,
        seat: ill.seat,
        lane: null,
        targetId: null,
        sourceId: null,
        inert: false,
        shield: e.shield,
        moveSpeed: e.speed * hz,
        effects: effectsOf(world, e, team),
        disabled: isDisabled(e),
        rooted: (e.cc & CC_ROOT) !== 0,
        casting: null,
        vx: 0,
        vy: 0,
        rangeLeft: 0,
        program: null,
        vision: 0,
        hidden: false,
      };
    }
  }
  return {
    buffs: e.kind === "operative" ? buffsOf(world, e) : e.kind === "pickup" ? [pickupBuff(ctx, world, e)] : [],
    expiresIn: e.kind === "pickup" ? Math.max(0, e.expireTick - world.tick) : 0,
    detects: own && (e.detects || e.trueSight > 0) && visionOf(e) > 0,
    attackCharge: attackChargeOf(world, e, own),
    id: e.alias[team],
    kind: e.kind as EntityView["kind"],
    subtype: e.subtype,
    team: viewTeam(e.team),
    x: e.x,
    y: e.y,
    radius: e.radius,
    integrity: e.hp,
    maxIntegrity: e.maxHp,
    seat: e.seat,
    lane: e.kind === "drone" && e.lane >= 0 ? ctx.laneIds[e.lane] : null,
    targetId: hideIntent || e.targetId === 0 ? null : visibleAlias(world, team, e.targetId),
    sourceId,
    inert: e.inert,
    shield: e.shield,
    moveSpeed: e.kind === "projectile" || e.kind === "pickup" ? 0 : e.speed * hz,
    effects: effectsOf(world, e, team),
    disabled: isDisabled(e),
    rooted: (e.cc & CC_ROOT) !== 0,
    casting: e.kind === "operative" ? castingOf(world, e) : null,
    vx: o !== null && o.type === "shot" ? o.vx * hz : 0,
    vy: o !== null && o.type === "shot" ? o.vy * hz : 0,
    rangeLeft: o !== null && o.type === "shot" ? o.left : 0,
    program: o !== null && sourceId !== null ? o.exec.prog.id : null,
    vision: own ? visionOf(e) : 0,
    hidden: own && hiddenFromEnemies(world, e),
  };
}

export function zoneView(world: World, team: 0 | 1, e: Entity): ZoneView | null {
  const o = e.obj;
  if (o === null || o.type !== "zone") return null;
  const sourceId = visibleProgramSource(world, team, e.srcId);
  return {
    id: e.alias[team],
    kind: o.mode,
    team: viewTeam(e.team),
    x: e.x,
    y: e.y,
    radius: e.radius,
    ticksLeft: o.until >= FOREVER ? null : Math.max(0, (o.mode === "telegraph" ? o.next : o.until) - world.tick),
    follows: o.followId !== 0,
    stopsMove: o.stopsMove ?? "none",
    stopsShots: o.stopsShots ?? "none",
    sourceId,
    program: sourceId !== null ? o.exec.prog.id : null,
  };
}
