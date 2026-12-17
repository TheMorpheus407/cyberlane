// Charges instead of cooldowns (spec v3 section 7). Every Program holds up to N charges and one number, `fill`,
// that counts toward the next one. Recharge sources are blocks (`rch.*`); each turns events of the match into
// fill. This file routes the events to the sources of the right player.
import type { Entity, Player } from "../types.ts";
import { CC_BREAK } from "../types.ts";
import { getEntity } from "../world/entity.ts";
import { lockProgramsByStatus } from "./exec.ts";
import type { Activation, CompiledProgram, ProgramState, Rt } from "./types.ts";

/** True when a Program accelerates cooldowns/recharges (`cd.reduce`, `cd.reset`, or `st.boost` recharge). */
export function programHasCooldownAccel(prog: CompiledProgram): boolean {
  for (let i = 0; i < prog.nodes.length; i++) {
    const nd = prog.nodes[i];
    if (nd.block === "cd.reduce" || nd.block === "cd.reset") return true;
    if (nd.block === "st.boost" && nd.p.stat === "recharge") return true;
  }
  return false;
}

/** True when a Program recharges from Program hits (`rch.hit` with `with: "program"` or `"any"`). */
export function programHasHitRecharge(prog: CompiledProgram): boolean {
  for (let i = 0; i < prog.sources.length; i++) {
    const src = prog.sources[i];
    if (src.block === "rch.hit" && src.p.with !== "attack") return true;
  }
  return false;
}

export type RechargeEventType = "tick" | "hit" | "lastHit" | "takedown" | "damageTaken" | "catch";

export interface RechargeEvent {
  type: RechargeEventType;
  /** The Operative whose Programs may recharge. */
  owner: Entity;
  /** Class of the other unit, as recharge sources name it; "" if it has none. */
  cls: string;
  /** damageTaken: Integrity lost. hit: 1. */
  amount: number;
  /** hit: the hit was a basic attack (otherwise an active Program hit). */
  viaAttack: boolean;
  /** catch, hit: the Program involved, or "". */
  programId: string;
  /** hit: true when the hitting Program itself recharges from Program hits. */
  fromHitRecharge: boolean;
  /** hit: the Activation of a Program cast, used to cap AoE hits to one hit per cast per source. */
  act: Activation | null;
}

/** Adds progress toward the next charge. Nothing is banked beyond the maximum. */
export function addFill(ps: ProgramState, gain: number): void {
  const max = ps.prog.maxCharges;
  if (gain <= 0 || ps.charges >= max) return;
  ps.fill += gain;
  while (ps.fill >= 1 - 1e-9 && ps.charges < max) {
    ps.charges++;
    ps.fill = Math.max(0, ps.fill - 1);
  }
  if (ps.charges >= max) ps.fill = 0;
}

/** Offers an event to every recharge source of every Program of a player. */
export function recharge(rt: Rt, player: Player, ev: RechargeEvent): void {
  rechargeList(rt, player.programs, ev);
  if (player.granted.length > 0) rechargeList(rt, player.granted, ev);
}

/**
 * The recharge share that the owner's own bought Programs hold without end (an always-on passive, a toggle that is
 * on), read from the statuses as derive.ts reads them: own always-on Daemons are off under cc.break.
 */
function heldRechargeBoost(rt: Rt, owner: Entity): number {
  let held = 0;
  const broken = (owner.cc & CC_BREAK) !== 0;
  const list = rt.world.statuses;
  for (let i = 0; i < list.length; i++) {
    const s = list[i];
    if (s.targetId !== owner.id || s.kind !== "buff" || s.stat !== "recharge") continue;
    const x = s.exec;
    if (!x.standing || x.ownerId !== owner.id || x.granted === true || (broken && x.kind === "daemon")) continue;
    held += s.value;
  }
  return held;
}

function rechargeList(rt: Rt, list: ProgramState[], ev: RechargeEvent): void {
  // st.boost "recharge" (the OVERCLOCK buff): every non-accelerator Program's sources fill faster by that share.
  // Structural rule (Feedback): recharge boosts that come from casts and triggers never accelerate
  // cooldown-acceleration Programs (`cd.reduce`, `cd.reset`, `st.boost` recharge) so recharge accelerators cannot
  // compound in a self-reinforcing loop. What the owner's own Programs hold without end (an always-on passive, a
  // toggle that is on) cannot loop and speeds them as it speeds every other Program, with Recharge haste: adding an
  // accelerator to a Program never takes OVERCLOCK away from it.
  const fullFactor = 1 + ev.owner.rechargeBoost;
  const statusBoosted = ev.owner.rechargeBoost > ev.owner.baseRechargeHaste + 1e-9;
  // Read when an accelerator first gains: Recharge haste and the held share, capped as rechargeBoost is.
  let baseFactor = -1;
  let heldBoosted = false;
  let accelerated = false;
  for (let i = 0; i < list.length; i++) {
    const ps = list[i];
    if (ps.charges >= ps.prog.maxCharges) continue;
    const sources = ps.prog.sources;
    let gain = 0;
    for (let k = 0; k < sources.length; k++) {
      const src = sources[k];
      if (src.spec.gain) gain += src.spec.gain(rt, src, ev, ps);
    }
    if (gain > 0) {
      const accel = programHasCooldownAccel(ps.prog);
      if (accel && baseFactor < 0) {
        const held = statusBoosted ? heldRechargeBoost(rt, ev.owner) : 0;
        baseFactor = 1 + Math.min(1.25, Math.max(0, ev.owner.baseRechargeHaste + held));
        heldBoosted = baseFactor > 1 + Math.min(1.25, Math.max(0, ev.owner.baseRechargeHaste)) + 1e-9;
      }
      const factor = accel ? baseFactor : fullFactor;
      addFill(ps, gain * factor);
      if (accel ? heldBoosted : statusBoosted) accelerated = true;
    }
  }
  // Accelerating recharge (even inside own base) marks the recharge-boost Program as in use.
  if (accelerated) lockProgramsByStatus(rt, ev.owner, (kind, stat) => kind === "buff" && stat === "recharge");
}

function hasNone(player: Player): boolean {
  return player.programs.length === 0 && player.granted.length === 0;
}

/** Once per tick: the sources that run on time, on standing still, on cover and on distance walked. */
export function tickCharges(rt: Rt): void {
  for (const player of rt.world.players) {
    if (hasNone(player)) continue;
    const ev: RechargeEvent = {
      type: "tick",
      owner: getEntity(rt.world, player.entityId) as Entity,
      cls: "",
      amount: 0,
      viaAttack: false,
      programId: "",
      fromHitRecharge: false,
      act: null,
    };
    recharge(rt, player, ev);
  }
}

function event(
  type: RechargeEventType,
  owner: Entity,
  cls: string,
  amount: number,
  viaAttack: boolean,
  programId: string,
  fromHitRecharge = false,
  act: Activation | null = null,
): RechargeEvent {
  return { type, owner, cls, amount, viaAttack, programId, fromHitRecharge, act };
}

/** A direct hit by a player's basic attack or active Program landed on `cls`. */
export function noteHit(
  rt: Rt,
  seat: number,
  cls: string,
  viaAttack: boolean,
  programId: string,
  fromHitRecharge = false,
  act: Activation | null = null,
): void {
  const player = rt.world.players[seat];
  if (!player || hasNone(player) || cls === "") return;
  recharge(rt, player, event("hit", getEntity(rt.world, player.entityId) as Entity, cls, 1, viaAttack, programId, fromHitRecharge, act));
}

/** Rolling 15 s burst ceiling and 60 s sustained ceiling of post-haste Integrity lost credited toward `rch.damage_taken`. */
export const DAMAGE_TAKEN_RECHARGE_BURST_LIVES = 0.35;
export const DAMAGE_TAKEN_RECHARGE_LIVES_PER_MINUTE = 0.9;

function wantsDamageTaken(list: ProgramState[], cls: string): boolean {
  for (let i = 0; i < list.length; i++) {
    const ps = list[i];
    if (ps.charges >= ps.prog.maxCharges) continue;
    const sources = ps.prog.sources;
    for (let k = 0; k < sources.length; k++) {
      if (sources[k].block === "rch.damage_taken" && (sources[k].p.classes as string[]).indexOf(cls) >= 0) return true;
    }
  }
  return false;
}

/** A player's Operative lost actual Integrity (after shields) to a unit of class `cls`. */
export function noteDamageTaken(rt: Rt, seat: number, cls: string, amount: number): void {
  const player = rt.world.players[seat];
  if (!player || hasNone(player) || cls === "" || amount <= 0) return;
  if (!wantsDamageTaken(player.programs, cls) && !wantsDamageTaken(player.granted, cls)) return;
  const owner = getEntity(rt.world, player.entityId) as Entity;
  // Structural rule (Feedback): cap rolling 15 s burst (0.35 * maxHp) and 60 s sustained (0.90 * maxHp)
  // post-haste damage-taken recharge credit so shield/heal/lifesteal + rechargeHaste + rch.damage_taken
  // cannot chain mid-duel resets or immortality loops.
  const hz = rt.ctx.rules.tickRate;
  const minuteCutoff = rt.world.tick - 60 * hz;
  const burstCutoff = rt.world.tick - 15 * hz;
  const hist = player.dmgRchHist;
  let w = 0;
  let usedMin = 0;
  let usedBurst = 0;
  for (let i = 0; i < hist.length; i += 2) {
    if (hist[i] > minuteCutoff) {
      hist[w] = hist[i];
      hist[w + 1] = hist[i + 1];
      usedMin += hist[i + 1];
      if (hist[i] > burstCutoff) usedBurst += hist[i + 1];
      w += 2;
    }
  }
  hist.length = w;
  const factor = 1 + Math.max(0, owner.rechargeBoost);
  const effIncoming = amount * factor;
  const minCap = Math.max(1, owner.maxHp * DAMAGE_TAKEN_RECHARGE_LIVES_PER_MINUTE);
  const burstCap = Math.max(1, owner.maxHp * DAMAGE_TAKEN_RECHARGE_BURST_LIVES);
  const effCredit = Math.max(0, Math.min(effIncoming, minCap - usedMin, burstCap - usedBurst));
  if (effCredit <= 0) return;
  if (hist.length >= 2 && hist[hist.length - 2] === rt.world.tick) {
    hist[hist.length - 1] += effCredit;
  } else {
    hist.push(rt.world.tick, effCredit);
  }
  recharge(rt, player, event("damageTaken", owner, cls, effCredit / factor, false, ""));
}

/** A player dealt the killing blow to a unit of class `cls`. */
export function noteLastHit(rt: Rt, seat: number, cls: string): void {
  const player = rt.world.players[seat];
  if (!player || hasNone(player) || cls === "") return;
  recharge(rt, player, event("lastHit", getEntity(rt.world, player.entityId) as Entity, cls, 1, false, ""));
}

/** A player took part in the death of an enemy Operative (kill or assist). */
export function noteTakedown(rt: Rt, seat: number): void {
  const player = rt.world.players[seat];
  if (!player || hasNone(player)) return;
  recharge(rt, player, event("takedown", getEntity(rt.world, player.entityId) as Entity, "enemyOperative", 1, false, ""));
}

/** A returning shot reached its owner. */
export function noteCatch(rt: Rt, seat: number, programId: string): void {
  const player = rt.world.players[seat];
  if (!player || hasNone(player)) return;
  recharge(rt, player, event("catch", getEntity(rt.world, player.entityId) as Entity, "", 1, false, programId));
}
