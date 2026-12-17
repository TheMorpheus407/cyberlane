// Combat, expiry, cleanse, stealth, echo, and revive hooks operating on `world.statuses`.
import type { Entity } from "../types.ts";
import { CC_CHARM, CC_FEAR, CC_HARD, CC_TAUNT, PROT_EVASION, PROT_SPELL_SHIELD, PROT_STASIS } from "../types.ts";
import { getEntity } from "../world/entity.ts";
import { deriveStats } from "./derive.ts";
import { recordUsedLock } from "./exec.ts";
import { CLEANSE_ALL_EXTRA, CLEANSE_CC_KINDS, addStatus, markDirty, removeStatuses } from "./status.ts";
import type { Exec, Rt, Status } from "./types.ts";

/**
 * Factor on the damage a unit takes while it is vulnerable (st.vulnerable): 1 plus the strongest share among
 * its statuses of that kind. Called by the damage step only for units that carry the flag.
 */
export function vulnerability(rt: Rt, target: Entity): number {
  let most = 0;
  const list = rt.world.statuses;
  for (let i = 0; i < list.length; i++) {
    const s = list[i];
    if (s.targetId === target.id && s.kind === "vulnerable" && s.value > most) most = s.value;
  }
  return 1 + most;
}

/**
 * Shields take damage before Integrity, oldest shield first, whatever the damage type (v2 section 10: Override
 * bypasses Plating and Firewall only). Returns the damage that is left.
 */
export function absorb(rt: Rt, target: Entity, amount: number): number {
  if (target.shield <= 0) return amount;
  const list = rt.world.statuses;
  let left = amount;
  for (let i = 0; i < list.length && left > 0; i++) {
    const s = list[i];
    if (s.targetId !== target.id || s.kind !== "shield" || s.value <= 0) continue;
    const take = Math.min(s.value, left);
    s.value -= take;
    left -= take;
    target.shield -= take;
    // A spent shield ends now; the status list drops it in its next pass.
    if (s.value <= 0) s.until = rt.world.tick;
  }
  if (target.shield < 0) target.shield = 0;
  return left;
}

/**
 * One pass over all statuses per tick: ends what has run out or lost its unit, and returns the statuses whose
 * pulse is due (damage and healing over time), which the caller resolves through their blocks.
 */
export function expireStatuses(rt: Rt, due: Status[]): void {
  const world = rt.world;
  const list = world.statuses;
  let w = 0;
  for (let r = 0; r < list.length; r++) {
    const s = list[r];
    const t = getEntity(world, s.targetId);
    if (!t || !t.alive || t.removed) {
      markDirty(rt, s.targetId);
      continue;
    }
    // A pulse that falls on the last tick of the status still happens: two seconds at half a second are four.
    if (s.interval > 0 && world.tick >= s.next && world.tick <= s.until) {
      s.next += s.interval;
      due.push(s);
    }
    if (world.tick >= s.until) {
      markDirty(rt, s.targetId);
      continue;
    }
    list[w++] = s;
  }
  list.length = w;
}

/**
 * Spell shield (def.spell_shield): negates one hostile Program/Daemon activation hitting `target`, including every
 * sibling effect of that same activation resolving on the same tick. Returns true if the effect was blocked.
 */
export function consumeSpellShield(rt: Rt, target: Entity, x: Exec): boolean {
  if ((target.prot & PROT_SPELL_SHIELD) === 0) return false;
  const tick = rt.world.tick;
  const list = rt.world.statuses;
  // Already blocking this activation on this tick (multi-effect Program): block sibling effects too.
  for (let i = 0; i < list.length; i++) {
    const s = list[i];
    if (s.targetId === target.id && s.kind === "spell_shield" && s.stacks === x.act.id && s.next === tick) return true;
  }
  // Consume one charge of the oldest active spell shield.
  for (let i = 0; i < list.length; i++) {
    const s = list[i];
    if (s.targetId !== target.id || s.kind !== "spell_shield" || s.value <= 0 || tick >= s.until) continue;
    s.value -= 1;
    s.stacks = x.act.id;
    s.next = tick;
    if (s.value <= 0) {
      // Keep until tick + 1 so sibling effects of the same activation queued this tick are also blocked.
      s.until = tick + 1;
    }
    if (target.kind === "operative" && target.seat >= 0 && s.exec.seat === target.seat && !s.exec.granted) {
      recordUsedLock(rt, rt.world.players[target.seat], s.exec.copySource ?? s.exec.prog);
    }
    markDirty(rt, target.id);
    return true;
  }
  return false;
}

/**
 * Basic-attack evasion/block (def.evasion): returns true if an incoming basic attack misses. Status value 0 means
 * unlimited evasion for the duration; value > 0 counts remaining blocked attacks.
 */
export function consumeEvasion(rt: Rt, target: Entity): boolean {
  if ((target.prot & PROT_EVASION) === 0) return false;
  const tick = rt.world.tick;
  const list = rt.world.statuses;
  for (let i = 0; i < list.length; i++) {
    const s = list[i];
    if (s.targetId === target.id && s.kind === "evasion" && s.value === 0 && tick < s.until) {
      if (target.kind === "operative" && target.seat >= 0 && s.exec.seat === target.seat && !s.exec.granted) {
        recordUsedLock(rt, rt.world.players[target.seat], s.exec.copySource ?? s.exec.prog);
      }
      return true;
    }
  }
  for (let i = 0; i < list.length; i++) {
    const s = list[i];
    if (s.targetId !== target.id || s.kind !== "evasion" || s.value <= 0 || tick >= s.until) continue;
    s.value -= 1;
    if (s.value <= 0) {
      s.value = -1;
      s.until = tick;
      markDirty(rt, target.id);
    }
    if (target.kind === "operative" && target.seat >= 0 && s.exec.seat === target.seat && !s.exec.granted) {
      recordUsedLock(rt, rt.world.players[target.seat], s.exec.copySource ?? s.exec.prog);
    }
    return true;
  }
  return false;
}

/**
 * Cleanse (def.cleanse): removes hostile CC (never airborne, suppress, or stasis) and, with scope "all", hostile
 * debuffs, vulnerabilities, DoTs, reveals, healing reductions, echoes, stuck fuses, and enemy marks.
 */
export function cleanseStatuses(rt: Rt, target: Entity, scope: "cc" | "all"): number {
  let removed = 0;
  removeStatuses(rt, (s) => {
    if (s.targetId !== target.id || s.exec.team === target.team) return false;
    const hit = CLEANSE_CC_KINDS.has(s.kind) || (scope === "all" && CLEANSE_ALL_EXTRA.has(s.kind));
    if (hit) removed++;
    return hit;
  });
  return removed;
}

/** Scales incoming healing by the target's active st.heal_reduction (0..0.85). */
export function applyHealCut(target: Entity, amount: number): number {
  if (amount <= 0 || target.healCut <= 0) return amount;
  return amount * (1 - target.healCut);
}

/**
 * Breaks stealth/camouflage/disguise on hostile action (attacking or casting) or breaks disguise on taking damage.
 * Re-derives stats immediately so same-tick vision and events see the revealed state.
 */
export function breakStealth(rt: Rt, e: Entity, reason: "act" | "damage"): void {
  if (e.stealth === 0 && e.disguise === "") return;
  if (reason === "damage") {
    if (e.disguise === "") return;
    removeStatuses(rt, (s) => s.targetId === e.id && s.kind === "disguise");
  } else {
    removeStatuses(rt, (s) => s.targetId === e.id && (s.kind === "stealth" || s.kind === "camouflage" || s.kind === "disguise"));
  }
  deriveStats(rt, e);
}

/** Feeds post-mitigation Integrity damage into active dmg.echo marks on `target`. */
export function recordEchoDamage(rt: Rt, target: Entity, attackerId: number, attackerTeam: number, dealt: number, fromEcho: boolean): void {
  if (dealt <= 0 || fromEcho || target.statusCount === 0) return;
  const list = rt.world.statuses;
  for (let i = 0; i < list.length; i++) {
    const s = list[i];
    if (s.targetId !== target.id || s.kind !== "echo" || rt.world.tick >= s.until) continue;
    if (s.stat === "team") {
      if (attackerTeam === s.exec.team) s.value += dealt;
    } else if (attackerId === s.exec.ownerId) {
      s.value += dealt;
    }
  }
}

/**
 * Intercepts lethal damage if `target` holds an active `def.revive` status: prevents death completely (no kill/assist
 * bounty, no death count, no trg.on_death), places target in `reviving` stasis for `delay`, then restores `hpPct`.
 */
export function tryRevive(rt: Rt, target: Entity): boolean {
  if (target.kind !== "operative" || target.statusCount === 0) return false;
  const list = rt.world.statuses;
  let found: Status | undefined;
  for (let i = 0; i < list.length; i++) {
    const s = list[i];
    if (s.targetId === target.id && s.kind === "revive" && rt.world.tick < s.until) {
      found = s;
      break;
    }
  }
  if (!found) return false;
  const delaySecs = found.ax ?? 2;
  const hpPct = found.value;
  const exec = found.exec;
  const node = exec.prog.nodes[found.node];
  removeStatuses(rt, (s) => s === found);
  cleanseStatuses(rt, target, "all");
  target.hp = 1;
  target.killer = null;
  const d = Math.max(1, Math.round(delaySecs * rt.ctx.rules.tickRate));
  addStatus(rt, exec, node, target, "reviving", { value: hpPct, ticks: d, interval: d });
  deriveStats(rt, target);
  return true;
}

/** Active forced-movement status on `e` (taunt, forced_attack, charm or fear), or null. */
export function forcedControl(world: { statuses: Status[] }, e: Entity): { kind: "taunt" | "forced_attack" | "fear" | "charm"; sourceId: number; casterSeat: number; casterTeam: 0 | 1 } | null {
  if ((e.cc & (CC_TAUNT | CC_FEAR | CC_CHARM)) === 0) return null;
  for (let i = 0; i < world.statuses.length; i++) {
    const s = world.statuses[i];
    if (s.targetId !== e.id) continue;
    if (s.kind === "taunt" || s.kind === "forced_attack" || s.kind === "charm" || s.kind === "fear") {
      return { kind: s.kind, sourceId: s.anchorId ?? s.exec.ownerId, casterSeat: s.exec.seat, casterTeam: s.exec.team };
    }
  }
  return null;
}

/** True if the unit cannot act at all right now: stunned, airborne, sleeping, suppressed, in stasis, or being pushed around. */
export function disabled(e: Entity): boolean {
  return (e.cc & CC_HARD) !== 0 || (e.prot & PROT_STASIS) !== 0 || (e.dispTicks > 0 && e.dispKind === 3);
}
