// Execution contexts, runtime resource payments, used-program locks, and standing-passive lifecycle.
import type { Entity, Player } from "../types.ts";
import { getEntity } from "../world/entity.ts";
import { dependentAugments } from "../systems/sellLock.ts";
import { emitPrivate } from "../systems/events.ts";
import { run, ticksOf } from "./api.ts";
import { removeZonesOf } from "./objects.ts";
import { removeStatuses } from "./status.ts";
import type { Activation, CNode, CompiledProgram, Exec, ProgramState, Rt, RuntimeCost } from "./types.ts";
import { FOREVER, blankCtx } from "./types.ts";

export function ownerEntity(rt: Rt, player: Player): Entity {
  return getEntity(rt.world, player.entityId) as Entity;
}

export function newActivation(rt: Rt): Activation {
  return { id: rt.world.nextExecId++, used: {} };
}

export function newExec(rt: Rt, player: Player, prog: CompiledProgram, kind: "program" | "daemon", act: Activation, standing: boolean): Exec {
  return {
    id: rt.world.nextExecId++,
    seat: player.seat,
    team: player.team,
    ownerId: player.entityId,
    prog,
    kind,
    standing,
    act,
    augments: { ...player.build.augments },
  };
}

export function recordUsedLock(rt: Rt, player: Player, prog: CompiledProgram, minUntil = 0): void {
  const lockTicks = rt.ctx.rules.credits.usedProgramLockTicks;
  if ((lockTicks <= 0 && minUntil <= rt.world.tick) || prog.innate === true) return;
  const until = Math.max(rt.world.tick + lockTicks, minUntil);
  // Snapshot only the Augments this Program scales with or synergises with.
  const deps = dependentAugments(prog);
  const augments: Record<string, number> = {};
  for (const augId of deps) {
    const lv = player.build.augments[augId] ?? 0;
    if (lv > 0) augments[augId] = lv;
  }
  for (let i = 0; i < player.usedLocks.length; i++) {
    if (player.usedLocks[i].prog.id === prog.id) {
      player.usedLocks[i].prog = prog;
      player.usedLocks[i].until = Math.max(player.usedLocks[i].until, until);
      for (const k of Object.keys(augments)) {
        player.usedLocks[i].augments[k] = Math.max(player.usedLocks[i].augments[k] ?? 0, augments[k] ?? 0);
      }
      return;
    }
  }
  player.usedLocks.push({ prog, until, augments });
}

/** Locks the owning Program(s) of any active status on `e` matching `pred` (unifies base-acting standing passives). */
export function lockProgramsByStatus(rt: Rt, e: Entity, pred: (kind: string, stat: string) => boolean): void {
  if (e.kind !== "operative" || e.seat < 0 || rt.ctx.rules.credits.usedProgramLockTicks <= 0) return;
  const player = rt.world.players[e.seat];
  if (!player) return;
  const list = rt.world.statuses;
  for (let i = 0; i < list.length; i++) {
    const s = list[i];
    if (s.targetId !== e.id || s.exec.seat !== e.seat || s.exec.granted) continue;
    if (pred(s.kind, s.stat)) recordUsedLock(rt, player, s.exec.copySource ?? s.exec.prog);
  }
}

/** Caps an expiry tick by a borrowed copy's hard lifetime (`x.expiresAt`), so no copy descendant outlives its borrow window. */
export function capUntil(rt: Rt, x: Exec, ticks: number): number {
  const raw = ticks >= FOREVER ? FOREVER : rt.world.tick + ticks;
  return x.expiresAt !== undefined ? Math.min(raw, x.expiresAt) : raw;
}

export function rootOf(prog: CompiledProgram): CNode {
  return prog.nodes[0];
}

export function canPay(e: Entity, cost: RuntimeCost, credits: number): string | null {
  if (cost.credits > 0 && credits < cost.credits) return "noCredits";
  if (e.bw < cost.bandwidth) return "noBandwidth";
  if (e.en < cost.energy) return "noEnergy";
  // Integrity paid as a cost cannot kill.
  if (cost.integrity > 0 && e.hp <= cost.integrity) return "noIntegrity";
  return null;
}

export function pay(e: Entity, cost: RuntimeCost, share: number): void {
  e.bw -= cost.bandwidth * share;
  e.en -= cost.energy * share;
  e.hp -= cost.integrity * share;
}

/** Credits per use: taken from the owner, who is told privately. Credits are only ever spent here. */
export function payCredits(rt: Rt, player: Player, cost: RuntimeCost): void {
  if (cost.credits <= 0) return;
  player.credits -= cost.credits;
  emitPrivate(rt.world, player.seat, { type: "credits", tick: rt.world.tick, amount: -cost.credits, reason: "programCost" });
}

function standingSlot(prog: CompiledProgram): string {
  return prog.kind === "toggle" ? "while" : "standing";
}

export function hasStanding(prog: CompiledProgram): boolean {
  const kids = rootOf(prog).kids[standingSlot(prog)];
  return kids !== undefined && kids.length > 0;
}

export function startStanding(rt: Rt, player: Player, ps: ProgramState): void {
  const e = ownerEntity(rt, player);
  const x = newExec(rt, player, ps.prog, ps.prog.kind === "toggle" ? "program" : "daemon", newActivation(rt), true);
  if (ps.granted) x.granted = true;
  const c = blankCtx(e.x, e.y);
  c.hold = true;
  run(rt, x, rootOf(ps.prog), standingSlot(ps.prog), c);
  ps.live = x;
}

export function stopStanding(rt: Rt, ps: ProgramState): void {
  const x = ps.live;
  if (x === null) return;
  ps.live = null;
  removeStatuses(rt, (s) => s.exec === x && s.until >= FOREVER);
  removeZonesOf(rt, x);
  const q = rt.world.fxQueue;
  let w = 0;
  for (let i = 0; i < q.length; i++) if (q[i].exec !== x) q[w++] = q[i];
  q.length = w;
}

export function periodOf(rt: Rt, prog: CompiledProgram): number {
  return prog.trigger !== null && prog.trigger.block === "trg.periodic" ? ticksOf(rt, prog.trigger.p.seconds as number) : 0;
}
