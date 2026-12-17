// Casting validation, wind-ups, channels, toggles, standing upkeep, and Program equipping/granting.
import { priceBuild } from "../pricing/price.ts";
import { emitCast, emitPrivate } from "../systems/events.ts";
import { inOwnBase } from "../systems/respawn.ts";
import type { Entity, Player } from "../types.ts";
import { CC_AIRBORNE, CC_GROUND, CC_NO_CAST, CC_ROOT, CC_SUPPRESS, PROT_STASIS, PROT_UNTARGETABLE } from "../types.ts";
import { resolveAlias, seenByTeam } from "../world/entity.ts";
import { isUnit, liveUnit, run, ticksOf } from "./api.ts";
import { repriceCopy } from "./blocks/interference.ts";
import { canPay, hasStanding, newActivation, newExec, ownerEntity, pay, payCredits, periodOf, recordUsedLock, rootOf, startStanding, stopStanding } from "./exec.ts";
import { resolveScaledNodeForEntity } from "./scaling.ts";
import { breakStealth, disabled } from "./status.ts";
import { fireDaemon, fireOnCast } from "./triggers.ts";
import type { CNode, CastAim, CompiledProgram, FxCtx, ProgramState, Rt } from "./types.ts";
import { CC_SILENCE, blankCtx, childCtx } from "./types.ts";

/** Cast command input shape. */
export interface CastCommand {
  program: string;
  /** Handle of the unit to cast on, from the player's own view. */
  target?: number;
  /** Aim point: where to shoot at, where to place, where to go. */
  x?: number;
  y?: number;
}

/**
 * Gives a player Programs that a rule owns (the Programs of a camp buff). They run like bought ones: always-on
 * parts start now, triggers fire, statuses and damage carry their lineage. They are not in the build, cannot be
 * cast, have no price, and start with their charges full. Returns their run-time states for `revokePrograms`.
 */
export function grantPrograms(rt: Rt, player: Player, compiled: CompiledProgram[]): ProgramState[] {
  const e = ownerEntity(rt, player);
  const out: ProgramState[] = [];
  for (const prog of compiled) {
    const ps: ProgramState = { prog, charges: prog.maxCharges, fill: 0, stage: 0, recastUntil: 0, live: null, procAcc: 0, nth: 0, nextPeriodic: rt.world.tick + periodOf(rt, prog), granted: true };
    player.granted.push(ps);
    out.push(ps);
    if (e.alive && prog.kind === "passive" && hasStanding(prog)) startStanding(rt, player, ps);
  }
  return out;
}

/** Takes granted Programs away again: their always-on statuses, zones and Sensors end; what is under way stays. */
export function revokePrograms(rt: Rt, player: Player, states: ProgramState[]): void {
  for (const ps of states) {
    stopStanding(rt, ps);
    const i = player.granted.indexOf(ps);
    if (i >= 0) player.granted.splice(i, 1);
  }
}

/**
 * Replaces a player's equipped Programs after a transaction.
 * A rebuild keeps charges only under the same id with unchanged charges block and structural skeleton, scaling
 * banked progress by price ratio so upgrading capability never mints pre-charged power.
 */
export function equipPrograms(rt: Rt, player: Player, compiled: CompiledProgram[]): void {
  const world = rt.world;
  const old = player.programs;
  const next: ProgramState[] = [];
  for (const prog of compiled) {
    let prev: ProgramState | undefined;
    for (const p of old) if (p.prog.id === prog.id) prev = p;
    const ps: ProgramState = { prog, charges: 0, fill: 0, stage: 0, recastUntil: 0, live: null, procAcc: 0, nth: 0, nextPeriodic: world.tick + periodOf(rt, prog) };
    if (prev && prev.prog.key === prog.key) {
      ps.prog = prev.prog;
      ps.charges = Math.min(prev.charges, prog.maxCharges);
      ps.fill = ps.charges >= prog.maxCharges ? 0 : prev.fill;
      ps.stage = prev.stage;
      ps.recastUntil = prev.recastUntil;
      ps.live = prev.live;
      if (ps.live !== null) ps.live.augments = { ...player.build.augments };
      ps.procAcc = prev.procAcc;
      ps.nth = prev.nth;
      ps.nextPeriodic = prev.nextPeriodic;
    } else if (prev && prev.prog.chargeKey === prog.chargeKey && prev.prog.skeletonKey === prog.skeletonKey && prog.maxCharges > 0) {
      const prevPrice = Math.max(1, priceBuild(rt.ctx.pricing, player.build.augments, [prev.prog]).total);
      const nextPrice = Math.max(1, priceBuild(rt.ctx.pricing, player.build.augments, [prog]).total);
      const ratio = nextPrice > prevPrice ? prevPrice / nextPrice : 1;
      const scaled = Math.min(prog.maxCharges, (prev.charges + prev.fill) * ratio);
      ps.charges = Math.min(prog.maxCharges, Math.floor(scaled + 1e-9));
      ps.fill = ps.charges >= prog.maxCharges ? 0 : Math.max(0, scaled - ps.charges);
    }
    next.push(ps);
  }
  for (const prev of old) {
    let kept = false;
    for (const ps of next) if (ps.live !== null && ps.live === prev.live) kept = true;
    if (!kept) stopStanding(rt, prev);
  }
  cancelCasting(rt, player, "rebuilt");
  player.programs = next;
  if (player.copy && !next.some((ps) => ps.prog.key === player.copy?.source.key)) player.copy = undefined;
  const e = ownerEntity(rt, player);
  if (e.alive) {
    for (const ps of next) if (ps.prog.kind === "passive" && ps.live === null && hasStanding(ps.prog)) startStanding(rt, player, ps);
  }
}

export function cancelCasting(rt: Rt, player: Player, reason: string): void {
  if (player.casting === null && player.channel === null) return;
  const e = ownerEntity(rt, player);
  const id = player.casting !== null ? player.casting.ps.prog.id : (player.channel as NonNullable<Player["channel"]>).ps.prog.id;
  player.casting = null;
  player.channel = null;
  e.busyUntil = rt.world.tick;
  emitPrivate(rt.world, player.seat, { type: "castEnded", tick: rt.world.tick, program: id, reason });
}

/** Ends a channel because its owner chose to do something else (move, attack, stop, cancel). */
export function interruptByOwner(rt: Rt, player: Player): void {
  if (player.channel !== null) cancelCasting(rt, player, "cancelled");
}

function aimOf(prog: CompiledProgram, stage: number): CastAim {
  return prog.aims[Math.min(stage, prog.aims.length - 1)];
}

/**
 * Checks a cast command against the rules and, if it is legal, spends the charge and the cost and starts the
 * cast. Returns null if the cast was accepted, otherwise the reason for the refusal.
 */
export function castProgram(rt: Rt, seat: number, cmd: CastCommand): string | null {
  const world = rt.world;
  const player = world.players[seat];
  const e = ownerEntity(rt, player);
  const copy = player.copy?.state.prog.id === cmd.program && world.tick < player.copy.until ? player.copy : undefined;
  if (copy && !repriceCopy(rt.ctx, player)) return "unknownProgram";
  const ps = copy?.state ?? player.programs.find((p) => p.prog.id === cmd.program);
  if (!ps) return "unknownProgram";
  if (!e.alive) return "dead";
  const prog = ps.prog;
  if (prog.kind === "passive") return "passive";
  if ((e.prot & PROT_STASIS) !== 0) return "disabled";
  const allowCleanse = prog.usableWhileDisabled === true && (e.cc & (CC_AIRBORNE | CC_SUPPRESS)) === 0;
  if ((disabled(e) || (e.cc & CC_NO_CAST) !== 0) && !allowCleanse) return "disabled";
  if (player.casting !== null || player.channel !== null) return "busy";
  if (prog.kind === "toggle" && ps.live !== null) {
    stopStanding(rt, ps);
    recordUsedLock(rt, player, prog);
    return null;
  }
  if ((e.cc & CC_SILENCE) !== 0 && !allowCleanse) return "silenced";
  let stage = 0;
  if (ps.stage > 0) {
    if (world.tick < ps.recastUntil) stage = ps.stage;
    else ps.stage = 0;
  }
  if (stage === 0) {
    if (ps.charges < 1) return "noCharge";
    const short = canPay(e, prog.cost, player.credits);
    if (short !== null) return short;
  }
  const aim = aimOf(prog, stage);
  if (aim.groundMobility && (e.cc & CC_ROOT) !== 0) return "rooted";
  if (aim.anyMobility && (e.cc & CC_GROUND) !== 0) return "grounded";

  const c = blankCtx(e.x, e.y);
  c.dx = player.team === 0 ? 1 : -1;
  let target: Entity | undefined;
  if (aim.kind === "enemy" || aim.kind === "ally") {
    if (cmd.target === undefined) {
      if (aim.kind === "ally" && aim.includeSelf) target = e;
      else return "needsTarget";
    } else {
      target = resolveAlias(world, player.team, cmd.target);
      if (!target || (target.team !== player.team && !seenByTeam(target, player.team))) return "notVisible";
    }
    if (!target.alive || target.inert || !isUnit(target)) return "invalidTarget";
    if ((target.prot & (PROT_UNTARGETABLE | PROT_STASIS)) !== 0) return "untargetable";
    const enemy = target.team !== player.team;
    if (enemy !== (aim.kind === "enemy")) return "wrongSide";
    if (aim.classes.indexOf(target.kind) < 0) return "wrongClass";
    if (target.kind === "structure" && !target.vulnerable) return "invulnerable";
    if (target.id === e.id && !aim.includeSelf) return "notSelf";
    const dx = target.x - e.x;
    const dy = target.y - e.y;
    let aimRange = aim.range;
    if (aim.rangeNodes && aim.rangeNodes.length > 0) {
      let scaledMin = Infinity;
      for (let ri = 0; ri < aim.rangeNodes.length; ri++) {
        const rn = resolveScaledNodeForEntity(prog.nodes[aim.rangeNodes[ri]], e, rt.ctx.rules.tickRate);
        scaledMin = Math.min(scaledMin, rn.p.range as number);
      }
      if (scaledMin < Infinity) aimRange = scaledMin;
    }
    const reach = aimRange + target.radius;
    if (dx * dx + dy * dy > reach * reach) return "outOfRange";
    c.aimId = target.id;
    c.ax = target.x;
    c.ay = target.y;
  }
  if (cmd.x !== undefined && cmd.y !== undefined) {
    const g = rt.ctx.grid;
    c.ax = Math.max(0, Math.min(g.width, cmd.x));
    c.ay = Math.max(0, Math.min(g.height, cmd.y));
  } else if (aim.kind === "point") {
    return "needsPoint";
  }
  const ax = c.ax - e.x;
  const ay = c.ay - e.y;
  const ad = Math.sqrt(ax * ax + ay * ay);
  if (ad > 1e-6) {
    c.dx = ax / ad;
    c.dy = ay / ad;
    e.facingX = c.dx;
    e.facingY = c.dy;
  }

  const copyUntil = copy?.until;
  const copySource = copy?.source;
  const castTicks = ticksOf(rt, prog.castSeconds);
  if (copyUntil !== undefined && world.tick + castTicks >= copyUntil) return "expired";
  if (stage === 0) {
    ps.charges--;
    pay(e, prog.cost, 1);
    payCredits(rt, player, prog.cost);
  }
  recordUsedLock(rt, player, copySource ?? prog);
  if (copy) player.copy = undefined;
  if (e.stealth > 0 || e.disguise !== "") breakStealth(rt, e, "act");
  // A cast keeps cover from hiding the caster through its wind-up and for a while after (spec v3 section 7,
  // concealment). The Uplink only takes its owner home: recalling from cover gives nothing away.
  if (prog.innate !== true) e.exposedUntil = Math.max(e.exposedUntil, world.tick + castTicks + rt.ctx.rules.revealAfterActTicks);
  emitCast(world, e, prog.id, castTicks, target, c.ax, c.ay, aim.kind);
  if (prog.kind === "toggle" && prog.group !== "none") {
    for (const other of player.programs) {
      if (other !== ps && other.prog.kind === "toggle" && other.prog.group === prog.group) stopStanding(rt, other);
    }
  }
  if (castTicks > 0) {
    player.casting = { ps, endTick: world.tick + castTicks, stage, c, ...(copyUntil !== undefined ? { copyUntil, copySource } : {}) };
    e.busyUntil = world.tick + castTicks;
  } else {
    release(rt, player, ps, stage, c, copyUntil, copySource);
  }
  return null;
}

function release(rt: Rt, player: Player, ps: ProgramState, stage: number, c: FxCtx, copyUntil?: number, copySource?: CompiledProgram): void {
  const world = rt.world;
  const prog = ps.prog;
  if (copyUntil !== undefined && world.tick >= copyUntil) {
    emitPrivate(world, player.seat, { type: "castEnded", tick: world.tick, program: prog.id, reason: "expired" });
    return;
  }
  const e = ownerEntity(rt, player);
  const aim = aimOf(prog, stage);
  if (aim.kind === "enemy" || aim.kind === "ally") {
    const t = liveUnit(rt, c.aimId);
    if (!t || (t.prot & (PROT_UNTARGETABLE | PROT_STASIS)) !== 0) {
      emitPrivate(world, player.seat, { type: "castEnded", tick: world.tick, program: prog.id, reason: "targetGone" });
      return;
    }
  }
  c.x = e.x;
  c.y = e.y;
  c.sx = e.x;
  c.sy = e.y;
  // Fog-safe Signal Copy memory: record only when an opposing team actually saw this eligible release (never from fog or disguise, never copies of copies).
  if (!ps.granted && !prog.innate && !prog.recast && (prog.kind === "active" || prog.kind === "channel") && !prog.nodes.some((node) => node.block === "frm.copy")) {
    const opp: 0 | 1 = player.team === 0 ? 1 : 0;
    if (seenByTeam(e, opp) && e.disguise === "") player.lastSeenCast[opp] = prog;
  }
  const root = rootOf(prog);
  const stages = prog.recast !== null ? prog.recast.kids.stages : [];
  if (stage < stages.length) {
    ps.stage = stage + 1;
    const recEnd = world.tick + ticksOf(rt, (prog.recast as CNode).p.window as number);
    ps.recastUntil = copyUntil !== undefined ? Math.min(recEnd, copyUntil) : recEnd;
  } else {
    ps.stage = 0;
  }
  if (prog.kind === "toggle") {
    startStanding(rt, player, ps);
    fireOnCast(rt, player);
    return;
  }
  const x = newExec(rt, player, prog, "program", newActivation(rt), false);
  if (ps.granted) x.granted = true;
  if (copyUntil !== undefined) x.expiresAt = copyUntil;
  if (copySource !== undefined) x.copySource = copySource;
  if (prog.kind === "channel") {
    const secs = ticksOf(rt, root.p.seconds as number);
    const interval = ticksOf(rt, root.p.interval as number);
    const chEnd = copyUntil !== undefined ? Math.min(world.tick + secs, copyUntil) : world.tick + secs;
    if (chEnd <= world.tick) return;
    player.channel = { ps, exec: x, startTick: world.tick, endTick: chEnd, nextTick: world.tick + interval, c };
    e.busyUntil = chEnd;
    run(rt, x, root, "onStart", c);
    fireOnCast(rt, player);
    return;
  }
  if (stage === 0) run(rt, x, root, "do", c);
  else run(rt, x, prog.nodes[stages[stage - 1]], "do", c);
  fireOnCast(rt, player);
}

export function updateCasting(rt: Rt, player: Player, e: Entity): void {
  const world = rt.world;
  const cast = player.casting;
  if (cast !== null) {
    if (!e.alive || disabled(e)) {
      cancelCasting(rt, player, "interrupted");
    } else if (cast.copyUntil !== undefined && world.tick >= cast.copyUntil) {
      cancelCasting(rt, player, "expired");
    } else if (world.tick >= cast.endTick) {
      player.casting = null;
      release(rt, player, cast.ps, cast.stage, cast.c, cast.copyUntil, cast.copySource);
    }
  }
  const ch = player.channel;
  if (ch !== null) {
    const root = rootOf(ch.ps.prog);
    if (!e.alive || disabled(e) || (root.p.breaksOnDamage === true && e.hurtTick >= ch.startTick)) {
      cancelCasting(rt, player, "interrupted");
      return;
    }
    const c = childCtx(ch.c);
    c.x = e.x;
    c.y = e.y;
    c.sx = e.x;
    c.sy = e.y;
    if (world.tick >= ch.endTick) {
      player.channel = null;
      if (ch.exec.expiresAt === undefined || world.tick < ch.exec.expiresAt) run(rt, ch.exec, root, "onComplete", c);
    } else if (world.tick >= ch.nextTick) {
      ch.nextTick += ticksOf(rt, root.p.interval as number);
      run(rt, ch.exec, root, "onTick", c);
    }
  }
}

export function updateStanding(rt: Rt, player: Player, e: Entity, list: ProgramState[]): void {
  const outsideBase = e.alive && !inOwnBase(rt.ctx, e);
  const movingWithStandingEffect =
    e.alive && e.pathIdx < e.path.length && (e.speed > e.baseSpeed + 1e-9 || e.terrainPass || e.stealth > 0);
  for (const ps of list) {
    const prog = ps.prog;
    if (prog.kind === "toggle" && ps.live !== null) {
      const share = 1 / rt.ctx.rules.tickRate;
      const u = prog.upkeep;
      if (!e.alive || e.bw < u.bandwidth * share || e.en < u.energy * share || (u.integrity > 0 && e.hp <= u.integrity * share)) stopStanding(rt, ps);
      else pay(e, u, share);
    }
    if ((outsideBase || movingWithStandingEffect) && ps.live !== null && !ps.granted) {
      recordUsedLock(rt, player, prog);
    }
    if (prog.trigger !== null && prog.trigger.block === "trg.periodic" && e.alive && rt.world.tick >= ps.nextPeriodic) {
      ps.nextPeriodic = rt.world.tick + ticksOf(rt, prog.trigger.p.seconds as number);
      fireDaemon(rt, player, ps, null, undefined);
    }
  }
}
