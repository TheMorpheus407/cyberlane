// Triggered Daemons: on-hit, on-program-hit, on-damage-taken, on-cast, on-kill, on-death, low-health, and deterministic rate triggers.
import type { DamageInstance, Entity, Player } from "../types.ts";
import { CC_BREAK } from "../types.ts";
import { getEntity } from "../world/entity.ts";
import { hitCtx, run } from "./api.ts";
import { canPay, newActivation, newExec, ownerEntity, pay, payCredits, recordUsedLock } from "./exec.ts";
import type { Activation, CNode, Exec, ProgramState, Rt } from "./types.ts";
import { blankCtx } from "./types.ts";

/**
 * Fires a triggered Daemon once, if it has a charge and can pay. `cause` is the execution whose hit set it off
 * (null for basic attacks and timers): inside one causal chain a Program enters once for free and then only as
 * often as its finite `chain` allowance says (v2 section 32).
 */
export function fireDaemon(
  rt: Rt,
  player: Player,
  ps: ProgramState,
  cause: Exec | null,
  target: Entity | undefined,
  reflect = false,
  place?: { x: number; y: number },
): boolean {
  const prog = ps.prog;
  const trigger = prog.trigger as CNode;
  const e = ownerEntity(rt, player);
  // Break (cc.break) suspends the owner's passive Programs (Daemons) for its duration (spec v3 section 7).
  if ((e.cc & CC_BREAK) !== 0) return false;
  const usedKey = `${player.seat}:${prog.id}`;
  let act: Activation;
  if (cause !== null) {
    act = cause.act;
    const used = act.used[usedKey];
    if (used === undefined) {
      act.used[usedKey] = 0;
    } else {
      const allowance = (trigger.p.chain as number | undefined) ?? 0;
      if (used >= allowance) return false;
      act.used[usedKey] = used + 1;
    }
  } else {
    act = newActivation(rt);
    act.used[usedKey] = 0;
  }
  if (prog.maxCharges > 0) {
    if (ps.charges < 1) return false;
    if (canPay(e, prog.cost, player.credits) !== null) return false;
    ps.charges--;
  } else if (canPay(e, prog.cost, player.credits) !== null) {
    return false;
  }
  pay(e, prog.cost, 1);
  payCredits(rt, player, prog.cost);
  if (!ps.granted) recordUsedLock(rt, player, prog);
  const x = newExec(rt, player, prog, "daemon", act, false);
  if (ps.granted) x.granted = true;
  if (reflect || (cause !== null && cause.reflect === true)) x.reflect = true;
  let c = blankCtx(place ? place.x : e.x, place ? place.y : e.y);
  c.dx = e.facingX;
  c.dy = e.facingY;
  if (target) c = hitCtx(c, target);
  run(rt, x, trigger, "effects", c);
  return true;
}

function fireChanceOf(
  rt: Rt,
  player: Player,
  list: ProgramState[],
  event: "attack" | "program_hit" | "damage_taken",
  target: Entity,
  cause: Exec | null,
  reflect: boolean,
): void {
  for (const ps of list) {
    const trigger = ps.prog.trigger;
    if (trigger === null || trigger.block !== "trg.chance" || trigger.p.on !== event) continue;
    if (target.team === player.team || (trigger.p.affects as string[]).indexOf(target.kind) < 0) continue;
    ps.procAcc += trigger.p.pct as number;
    if (ps.procAcc < 1 - 1e-9) continue;
    ps.procAcc = Math.max(0, ps.procAcc - 1);
    fireDaemon(rt, player, ps, cause, target, reflect);
  }
}

export function fireOnCast(rt: Rt, player: Player): void {
  const lists = player.granted.length > 0 ? [player.programs, player.granted] : [player.programs];
  for (const list of lists) {
    for (const ps of list) {
      const trigger = ps.prog.trigger;
      if (trigger === null || trigger.block !== "trg.on_cast") continue;
      ps.nth++;
      if (ps.nth < (trigger.p.every as number)) continue;
      ps.nth = 0;
      fireDaemon(rt, player, ps, null, undefined);
    }
  }
}

/** Fires trg.on_kill Daemons for `seat` when a kill, takedown, or last hit occurs. */
export function fireOnKill(rt: Rt, seat: number, event: "kill" | "takedown" | "last_hit", victim: Entity): void {
  const player = rt.world.players[seat];
  if (!player) return;
  const e = ownerEntity(rt, player);
  if (!e.alive) return;
  const lists = player.granted.length > 0 ? [player.programs, player.granted] : [player.programs];
  for (const list of lists) {
    for (const ps of list) {
      const trigger = ps.prog.trigger;
      if (trigger === null || trigger.block !== "trg.on_kill" || trigger.p.on !== event) continue;
      if (event === "last_hit" && (trigger.p.affects as string[]).indexOf(victim.kind) < 0) continue;
      const atVictim = trigger.p.at === "victim" ? { x: victim.x, y: victim.y } : undefined;
      fireDaemon(rt, player, ps, null, undefined, false, atVictim);
    }
  }
}

/** Fires trg.on_death Daemons at the dying Operative's position (only when death is not prevented by revive). */
export function fireOnDeath(rt: Rt, player: Player, e: Entity): void {
  const lists = player.granted.length > 0 ? [player.programs, player.granted] : [player.programs];
  for (const list of lists) {
    for (const ps of list) {
      const trigger = ps.prog.trigger;
      if (trigger === null || trigger.block !== "trg.on_death") continue;
      fireDaemon(rt, player, ps, null, undefined, false, { x: e.x, y: e.y });
    }
  }
}

/** Fires trg.low_health emergency Daemons when an Operative drops at or below the configured Integrity share. */
export function lowHealthCheck(rt: Rt, victim: Entity): void {
  if (!victim.alive || victim.removed || victim.seat < 0 || victim.maxHp <= 0) return;
  const player = rt.world.players[victim.seat];
  if (!player) return;
  const share = victim.hp / victim.maxHp;
  const lists = player.granted.length > 0 ? [player.programs, player.granted] : [player.programs];
  for (const list of lists) {
    for (const ps of list) {
      const trigger = ps.prog.trigger;
      if (trigger === null || trigger.block !== "trg.low_health") continue;
      if (share <= (trigger.p.below as number)) fireDaemon(rt, player, ps, null, undefined);
    }
  }
}

function fireOnProgramHitOf(rt: Rt, player: Player, list: ProgramState[], target: Entity, cause: Exec): void {
  for (const ps of list) {
    const trigger = ps.prog.trigger;
    if (trigger === null || trigger.block !== "trg.on_program_hit") continue;
    if (target.team === player.team || (trigger.p.affects as string[]).indexOf(target.kind) < 0) continue;
    ps.nth++;
    if (ps.nth < (trigger.p.every as number)) continue;
    ps.nth = 0;
    fireDaemon(rt, player, ps, cause, target);
  }
}

function fireOnHitOf(rt: Rt, player: Player, list: ProgramState[], target: Entity, weight: number, cause: Exec | null): void {
  for (const ps of list) {
    const trigger = ps.prog.trigger;
    if (trigger === null || trigger.block !== "trg.on_attack_hit") continue;
    if (target.team === player.team || (trigger.p.affects as string[]).indexOf(target.kind) < 0) continue;
    ps.procAcc += weight;
    if (ps.procAcc < 1 - 1e-9) continue;
    ps.procAcc = Math.max(0, ps.procAcc - 1);
    ps.nth++;
    if (ps.nth < (trigger.p.every as number)) continue;
    ps.nth = 0;
    fireDaemon(rt, player, ps, cause, target);
  }
}

/** A hit by `player` landed on `target` with the given proc weight: counts toward every on-hit Daemon. */
function fireOnHit(rt: Rt, player: Player, target: Entity, weight: number, cause: Exec | null): void {
  fireOnHitOf(rt, player, player.programs, target, weight, cause);
  if (player.granted.length > 0) fireOnHitOf(rt, player, player.granted, target, weight, cause);
}

/**
 * Called when a basic attack of an Operative has landed (damage applied or absorbed): the effects that rode on
 * the attack resolve on its target, and on-hit Daemons count the hit at full weight.
 */
export function attackLanded(rt: Rt, inst: DamageInstance, target: Entity): void {
  const player = rt.world.players[inst.attackerSeat];
  if (!player) return;
  const a = getEntity(rt.world, inst.attackerId);
  if (inst.riders) {
    for (const r of inst.riders) {
      const node = r.exec.prog.nodes[r.node];
      if (target.team === r.exec.team || (node.p.affects as string[]).indexOf(target.kind) < 0) continue;
      const c = blankCtx(a ? a.x : target.x, a ? a.y : target.y);
      run(rt, r.exec, node, "onHit", hitCtx(c, target));
    }
  }
  fireOnHit(rt, player, target, 1, null);
  fireChanceOf(rt, player, player.programs, "attack", target, null, false);
  if (player.granted.length > 0) fireChanceOf(rt, player, player.granted, "attack", target, null, false);
}

/** Called when a direct Program hit has landed: fires on-hit Daemons (via proc), trg.on_program_hit, and trg.chance. */
export function programHit(rt: Rt, inst: DamageInstance, target: Entity): void {
  const x = inst.exec;
  if (!x || x.reflect === true) return;
  const player = rt.world.players[inst.attackerSeat];
  if (!player) return;
  if (x.prog.proc > 0) fireOnHit(rt, player, target, x.prog.proc, x);
  if (inst.sourceKind === "program") {
    fireOnProgramHitOf(rt, player, player.programs, target, x);
    if (player.granted.length > 0) fireOnProgramHitOf(rt, player, player.granted, target, x);
    fireChanceOf(rt, player, player.programs, "program_hit", target, x, false);
    if (player.granted.length > 0) fireChanceOf(rt, player, player.granted, "program_hit", target, x, false);
  }
}

function fireDamageTakenOf(rt: Rt, player: Player, list: ProgramState[], attacker: Entity, inst: DamageInstance): void {
  for (const ps of list) {
    const trigger = ps.prog.trigger;
    if (trigger === null || trigger.block !== "trg.on_damage_taken") continue;
    if ((trigger.p.sources as string[]).indexOf(inst.sourceKind) < 0) continue;
    if ((trigger.p.affects as string[]).indexOf(attacker.kind) < 0) continue;
    fireDaemon(rt, player, ps, inst.exec ?? null, attacker, true);
  }
}

/**
 * Called when an Operative takes damage (including damage absorbed by shields). Fires reactive Daemons
 * (`trg.on_damage_taken`) back onto the attacker. Reflected damage, damage over time and structures never fire
 * this trigger, so two reactive builds cannot loop.
 */
export function damageTaken(rt: Rt, victim: Entity, attacker: Entity | undefined, inst: DamageInstance): void {
  if (!victim.alive || victim.removed || victim.seat < 0) return;
  if (!attacker || !attacker.alive || attacker.removed || attacker.team === victim.team) return;
  if (inst.sourceKind === "reflect" || inst.sourceKind === "dot" || inst.sourceKind === "world" || inst.sourceKind === "structure") return;
  const player = rt.world.players[victim.seat];
  if (!player) return;
  if (player.programs.length > 0) {
    fireDamageTakenOf(rt, player, player.programs, attacker, inst);
    fireChanceOf(rt, player, player.programs, "damage_taken", attacker, inst.exec ?? null, true);
  }
  if (player.granted.length > 0) {
    fireDamageTakenOf(rt, player, player.granted, attacker, inst);
    fireChanceOf(rt, player, player.granted, "damage_taken", attacker, inst.exec ?? null, true);
  }
}
