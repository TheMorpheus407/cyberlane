// Statuses: everything that sits on a unit for a while (control, buffs, shields, damage over time, stacks).
// All statuses of a match live in `world.statuses` in creation order. A unit's current stats are derived from
// its base stats and its statuses whenever the set changes; nothing is snapshotted beyond what a status stores.
import type { Entity } from "../types.ts";
import { PROT_CC_IMMUNE, PROT_STASIS } from "../types.ts";
import { getEntity } from "../world/entity.ts";
import { isObjectiveBoss } from "./api.ts";
import type { CNode, Exec, FxCtx, Rt, Status, StatusKind } from "./types.ts";
import { FOREVER } from "./types.ts";
import { allowedUptimeTicks, commitUptimeTicks, targetUptimeBucket } from "./uptime.ts";

export { deriveStats, flushDirty } from "./derive.ts";
export {
  absorb,
  applyHealCut,
  breakStealth,
  cleanseStatuses,
  consumeEvasion,
  consumeSpellShield,
  disabled,
  expireStatuses,
  forcedControl,
  recordEchoDamage,
  tryRevive,
  vulnerability,
} from "./statusHooks.ts";

/** Stats that `st.buff` and `st.debuff` may change (compute is Augment-only under base-stats-only scaling). */
export const BUFF_STATS = ["weaponPower", "plating", "firewall", "fireRate", "regen"];

export interface StatusOptions {
  value: number;
  /** Duration in ticks; FOREVER for standing statuses. */
  ticks: number;
  stat?: string;
  /** Identity for refreshing. Default: owner, Program, node and kind, so each block refreshes its own status. */
  key?: string;
  /** dot, hot: ticks between pulses. */
  interval?: number;
  c?: FxCtx;
  ax?: number;
  ay?: number;
  anchorId?: number;
}

export function markDirty(rt: Rt, id: number): void {
  const d = rt.world.statusDirty;
  if (d.indexOf(id) < 0) d.push(id);
}

/** Statuses of one unit with a given key, or undefined. */
export function findStatus(rt: Rt, targetId: number, key: string): Status | undefined {
  const list = rt.world.statuses;
  for (let i = 0; i < list.length; i++) {
    if (list[i].targetId === targetId && list[i].key === key) return list[i];
  }
  return undefined;
}

const CC_STATUS_KINDS = new Set<string>([
  "slow",
  "stun",
  "root",
  "airborne",
  "silence",
  "taunt",
  "forced_attack",
  "commandeer",
  "fear",
  "charm",
  "blind",
  "disarm",
  "sleep",
  "suppress",
  "ground",
  "tether",
  "polymorph",
  "break",
  "time_stop",
]);
export const CLEANSE_CC_KINDS = new Set<string>([
  "slow",
  "stun",
  "root",
  "silence",
  "taunt",
  "forced_attack",
  "commandeer",
  "fear",
  "charm",
  "blind",
  "disarm",
  "sleep",
  "ground",
  "tether",
  "polymorph",
  "break",
  "time_stop",
]);
export const CLEANSE_ALL_EXTRA = new Set<string>(["debuff", "vulnerable", "dot", "reveal", "heal_reduction", "echo", "stick", "stack"]);

/** True while a unit refuses new hostile crowd control (stasis or post-cleanse CC immunity). */
export function isCcImmune(e: Entity): boolean {
  return (e.prot & (PROT_CC_IMMUNE | PROT_STASIS)) !== 0;
}

const BOSS_IMMUNE_STATUS_KINDS = new Set<string>([
  ...CC_STATUS_KINDS,
  "stasis",
  "untargetable",
]);

function dummyStatus(kind: StatusKind, target: Entity, x: Exec, n: CNode, tick: number): Status {
  return { id: 0, kind, targetId: target.id, exec: x, node: n.idx, key: "", stat: "", value: 0, until: tick, next: 0, interval: 0, dist: 0, stacks: 0, mul: 1 };
}

/**
 * Puts a status on a unit. Stacking policy (one rule for every kind): an application with the same key on the
 * same unit replaces the earlier one, value and duration both. Different keys coexist; how they combine is
 * decided in `deriveStats` (strongest slow, strongest haste, sums for everything else).
 * Enforces explicit objective immunities (Pit Boss Wrecker) and hard rolling-window uptime ceilings.
 */
export function addStatus(rt: Rt, x: Exec, n: CNode, target: Entity, kind: StatusKind, o: StatusOptions): Status {
  const world = rt.world;
  const hostile = target.team !== x.team;
  // Pit Boss Wrecker (campId < 0) and inert objectives are immune to all CC, exile, and stasis statuses.
  if ((target.inert || isObjectiveBoss(target)) && BOSS_IMMUNE_STATUS_KINDS.has(kind)) {
    return dummyStatus(kind, target, x, n, world.tick);
  }
  // CC immunity (e.g. post-cleanse) and stasis refuse hostile CC applications.
  if (hostile && isCcImmune(target) && (CC_STATUS_KINDS.has(kind) || CLEANSE_CC_KINDS.has(kind))) {
    return dummyStatus(kind, target, x, n, world.tick);
  }
  const key = o.key ?? `${x.seat}:${x.prog.id}:${n.idx}:${kind}`;
  let ticks = o.ticks;
  let until = ticks >= FOREVER ? FOREVER : world.tick + ticks;
  if (x.expiresAt !== undefined) {
    until = Math.min(until, x.expiresAt);
    if (until <= world.tick) return dummyStatus(kind, target, x, n, world.tick);
    ticks = until - world.tick;
  }
  let interval = o.interval ?? 0;
  // Hard rolling-window uptime ceilings per unit across all sources (active, passive, periodic, scaled, or copied).
  const bucket = targetUptimeBucket(kind, hostile);
  if (bucket !== null) {
    const hz = rt.ctx.rules.tickRate;
    if (kind === "reviving") {
      commitUptimeTicks(target, bucket, world.tick, Math.max(1, until - world.tick), hz);
    } else {
      const req = ticks >= FOREVER ? Math.round(12 * hz) : Math.max(0, until - world.tick);
      let grant = allowedUptimeTicks(target, bucket, world.tick, req, hz);
      const caster = bucket === "cc_received" && target.kind === "operative" ? getEntity(world, x.ownerId) : undefined;
      if (caster && caster.kind === "operative" && grant > 0) {
        grant = allowedUptimeTicks(caster, "cc_dealt", world.tick, grant, hz);
      }
      if (grant <= 0) return dummyStatus(kind, target, x, n, world.tick);
      until = world.tick + grant;
      if (interval > grant) interval = grant;
      commitUptimeTicks(target, bucket, world.tick, grant, hz);
      if (caster && caster.kind === "operative") {
        commitUptimeTicks(caster, "cc_dealt", world.tick, grant, hz);
      }
    }
  }
  let s = findStatus(rt, target.id, key);
  // A refresh does not push back a pulse that is already on its way: re-applying damage over time every half
  // second must not make it tick more slowly.
  const keepPulse = s !== undefined && s.interval === interval && s.next > world.tick;
  const next = keepPulse ? (s as Status).next : interval > 0 ? world.tick + interval : 0;
  if (s) {
    s.exec = x;
    s.node = n.idx;
    s.kind = kind;
    s.value = o.value;
    s.until = until;
  } else {
    s = {
      id: world.nextStatusId++,
      kind,
      targetId: target.id,
      exec: x,
      node: n.idx,
      key,
      stat: o.stat ?? "",
      value: o.value,
      until,
      next: 0,
      interval: 0,
      dist: 0,
      stacks: 0,
      mul: 1,
    };
    world.statuses.push(s);
    target.statusCount++;
  }
  s.stat = o.stat ?? "";
  s.interval = interval;
  s.next = next;
  s.dist = o.c ? o.c.dist : 0;
  s.stacks = o.c ? o.c.stacks : 0;
  s.mul = o.c ? o.c.mul : 1;
  s.ax = o.ax;
  s.ay = o.ay;
  s.anchorId = o.anchorId;
  markDirty(rt, target.id);
  return s;
}

/**
 * Reduces finite crowd-control durations by the target's Control resilience (`e.resilience` in percentage points,
 * 0..50). Airborne knock-ups and suppresses bypass this helper so they retain their counterplay.
 */
export function ccTicks(target: Entity, ticks: number): number {
  if (ticks >= FOREVER || target.kind !== "operative" || target.resilience <= 0) return ticks;
  const factor = Math.max(0.2, 1 - target.resilience / 100);
  return Math.max(1, Math.round(ticks * factor));
}

/**
 * Control fatigue, a rule and not a price: hard control on an Operative lasts shorter when it follows hard
 * control closely. The unit carries a visible "fatigue" marker counting recent hard controls; each chained
 * control lasts `controlFatigueFactor^count` times its length. Returns the ticks the control lasts.
 */
export function hardControlTicks(rt: Rt, x: Exec, n: CNode, target: Entity, ticks: number): number {
  const settings = rt.ctx.rules.programs;
  const seconds = settings.controlFatigueSeconds ?? 0;
  const factor = settings.controlFatigueFactor ?? 1;
  if (seconds <= 0 || factor >= 1 || target.kind !== "operative") return ticks;
  const key = "fatigue";
  const marker = findStatus(rt, target.id, key);
  const count = marker ? marker.value : 0;
  let share = 1;
  for (let i = 0; i < count; i++) share *= factor;
  const lasts = Math.max(1, Math.round(ticks * share));
  addStatus(rt, x, n, target, "fatigue", { value: count + 1, ticks: lasts + Math.round(seconds * rt.ctx.rules.tickRate), key });
  return lasts;
}

/** Removes every status that matches; the units concerned get their stats derived again. */
export function removeStatuses(rt: Rt, match: (s: Status) => boolean): void {
  const list = rt.world.statuses;
  let w = 0;
  for (let r = 0; r < list.length; r++) {
    const s = list[r];
    if (match(s)) markDirty(rt, s.targetId);
    else list[w++] = s;
  }
  list.length = w;
}

/** Drops all statuses of a unit (it died). Standing statuses return with the owner (runtime.ts). */
export function clearStatusesOf(rt: Rt, e: Entity): void {
  if (e.statusCount === 0) return;
  removeStatuses(rt, (s) => s.targetId === e.id);
}
