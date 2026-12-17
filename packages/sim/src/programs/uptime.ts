// Hard runtime uptime ceilings per unit across all sources (active, passive, periodic, scaled, or copied).
// Enforced directly inside `addStatus()` via exact sliding-window interval unions so no build or ally combo
// can exceed the protected window share, regardless of price or cooldown manipulation.
import type { Entity } from "../types.ts";
import type { StatusKind } from "./runtimeTypes.ts";

export type UptimeBucket =
  | "immunity"
  | "stealth"
  | "true_sight"
  | "damage_reduction"
  | "cc_received"
  | "cc_dealt";

export interface UptimeRule {
  /** Rolling window length in seconds. */
  readonly windowSeconds: number;
  /** Maximum share (0..1) of any rolling window of length `windowSeconds` that this bucket may cover. */
  readonly maxShare: number;
}

/**
 * Hard runtime uptime limits per unit across all sources (spec v3 / invariants.md).
 * Every limit is checked over every rolling window `[t - W, t)` ending at any tick `t`.
 */
export const UPTIME_RULES: Record<UptimeBucket, UptimeRule> = {
  immunity: { windowSeconds: 12, maxShare: 0.3 },
  stealth: { windowSeconds: 12, maxShare: 0.35 },
  true_sight: { windowSeconds: 15, maxShare: 0.4 },
  damage_reduction: { windowSeconds: 12, maxShare: 0.45 },
  cc_received: { windowSeconds: 10, maxShare: 0.4 },
  cc_dealt: { windowSeconds: 10, maxShare: 0.45 },
};

export const UPTIME_BUCKETS: readonly UptimeBucket[] = [
  "immunity",
  "stealth",
  "true_sight",
  "damage_reduction",
  "cc_received",
  "cc_dealt",
];

/** Hard crowd-control statuses subject to the `cc_received` and `cc_dealt` rolling ceilings when hostile. */
export const HARD_CC_UPTIME_KINDS = new Set<StatusKind>([
  "stun",
  "airborne",
  "root",
  "silence",
  "taunt",
  "forced_attack",
  "fear",
  "charm",
  "sleep",
  "suppress",
  "polymorph",
  "time_stop",
  "break",
]);

/** Maps a status application to its target-side protected bucket, or null if uncapped. */
export function targetUptimeBucket(kind: StatusKind, hostile: boolean): UptimeBucket | null {
  if (kind === "invulnerable" || kind === "untargetable" || kind === "health_floor") return "immunity";
  if (kind === "stasis") return hostile ? "cc_received" : "immunity";
  if (kind === "reviving") return "immunity";
  if (kind === "stealth") return "stealth";
  if (kind === "true_sight") return "true_sight";
  if (kind === "damage_reduction") return "damage_reduction";
  if (hostile && HARD_CC_UPTIME_KINDS.has(kind)) return "cc_received";
  return null;
}

function pruneIntervals(ivs: number[] | undefined, minEnd: number): number[] {
  if (!ivs || ivs.length === 0) return [];
  let keepFrom = 0;
  while (keepFrom < ivs.length && ivs[keepFrom + 1] <= minEnd) keepFrom += 2;
  return keepFrom === 0 ? ivs : ivs.slice(keepFrom);
}

/** Returns a fresh sorted disjoint interval pair array representing `ivs ∪ [start, end)`. */
function unionWith(ivs: number[], start: number, end: number): number[] {
  if (end <= start) return ivs.slice();
  const out: number[] = [];
  let ns = start;
  let ne = end;
  let inserted = false;
  for (let i = 0; i < ivs.length; i += 2) {
    const s = ivs[i];
    const e = ivs[i + 1];
    if (e < ns) {
      out.push(s, e);
    } else if (s > ne) {
      if (!inserted) {
        out.push(ns, ne);
        inserted = true;
      }
      out.push(s, e);
    } else {
      if (s < ns) ns = s;
      if (e > ne) ne = e;
    }
  }
  if (!inserted) out.push(ns, ne);
  return out;
}

function coveredInWindow(u: number[], lo: number, hi: number): number {
  let sum = 0;
  for (let i = 0; i < u.length; i += 2) {
    const s = u[i];
    const e = u[i + 1];
    if (e <= lo) continue;
    if (s >= hi) break;
    const a = s > lo ? s : lo;
    const b = e < hi ? e : hi;
    if (b > a) sum += b - a;
  }
  return sum;
}

/** Exact global maximum of `|U ∩ [t - W, t)|` over all `t`: attains max at an interval end `e_i` or `s_i + W`. */
function maxOccupancyInWindow(u: number[], W: number): number {
  let best = 0;
  for (let i = 0; i < u.length; i += 2) {
    const start = u[i];
    const end = u[i + 1];
    const occEnd = coveredInWindow(u, end - W, end);
    if (occEnd > best) best = occEnd;
    const occStart = coveredInWindow(u, start, start + W);
    if (occStart > best) best = occStart;
  }
  return best;
}

/** Maximum ticks in `[0, reqTicks]` that `e` may receive in `bucket` starting at `now` without exceeding the rolling cap. */
export function allowedUptimeTicks(e: Entity, bucket: UptimeBucket, now: number, reqTicks: number, tickRate: number): number {
  if (reqTicks <= 0) return 0;
  const rule = UPTIME_RULES[bucket];
  const W = Math.max(1, Math.round(rule.windowSeconds * tickRate));
  const M = Math.max(1, Math.floor(W * rule.maxShare + 1e-9));
  const ivs = pruneIntervals(e.uptime[bucket], now - W);
  // Existing active overlap from `now` forward is already counted; never exceed M total new+existing ticks in window.
  let hi = Math.min(reqTicks, M);
  // If `ivs` already extends past `now`, an overlapping refresh up to that existing end adds 0 occupancy.
  let alreadyCoveredEnd = now;
  for (let i = 0; i < ivs.length; i += 2) {
    if (ivs[i] <= now && ivs[i + 1] > alreadyCoveredEnd) alreadyCoveredEnd = ivs[i + 1];
  }
  const free = Math.min(reqTicks, Math.max(0, alreadyCoveredEnd - now));
  if (hi < free) hi = free;
  if (maxOccupancyInWindow(unionWith(ivs, now, now + hi), W) <= M) return hi;
  let lo = free;
  if (lo > 0 && maxOccupancyInWindow(unionWith(ivs, now, now + lo), W) > M) lo = 0;
  while (lo < hi) {
    const mid = (lo + hi + 1) >> 1;
    if (maxOccupancyInWindow(unionWith(ivs, now, now + mid), W) <= M) lo = mid;
    else hi = mid - 1;
  }
  return lo;
}

/** Commits `[now, now + ticks)` into `e.uptime[bucket]` and prunes expired history outside the rolling window. */
export function commitUptimeTicks(e: Entity, bucket: UptimeBucket, now: number, ticks: number, tickRate: number): void {
  if (ticks <= 0) return;
  const rule = UPTIME_RULES[bucket];
  const W = Math.max(1, Math.round(rule.windowSeconds * tickRate));
  const pruned = pruneIntervals(e.uptime[bucket], now - W);
  e.uptime[bucket] = unionWith(pruned, now, now + ticks);
}

/**
 * Trims future reserved uptime past `now` when no status of `bucket` remains active on `e`
 * (e.g., stealth broken early by attacking, CC cleansed early, or unit died).
 */
export function trimUptimeAt(e: Entity, bucket: UptimeBucket, now: number): void {
  const ivs = e.uptime[bucket];
  if (!ivs || ivs.length === 0) return;
  let changed = false;
  for (let i = 0; i < ivs.length; i += 2) {
    if (ivs[i + 1] > now) {
      changed = true;
      break;
    }
  }
  if (!changed) return;
  const out: number[] = [];
  for (let i = 0; i < ivs.length; i += 2) {
    const s = ivs[i];
    const end = ivs[i + 1] > now ? now : ivs[i + 1];
    if (end > s) out.push(s, end);
  }
  if (out.length === 0) delete e.uptime[bucket];
  else e.uptime[bucket] = out;
}

/** Observed covered ticks in `[now - windowTicks, now)` for diagnostics and invariant tests. */
export function observedUptimeTicks(e: Entity, bucket: UptimeBucket, now: number, tickRate: number): number {
  const ivs = e.uptime[bucket];
  if (!ivs || ivs.length === 0) return 0;
  const W = Math.max(1, Math.round(UPTIME_RULES[bucket].windowSeconds * tickRate));
  return coveredInWindow(ivs, now - W, now);
}
