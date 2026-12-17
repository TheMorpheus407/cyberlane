// Hard runtime uptime ceilings per unit across all sources (active, passive, periodic, scaled, or copied).
// Enforced directly inside `addStatus()` via exact sliding-window interval unions so no build or ally combo
// can exceed the protected window share, regardless of price or cooldown manipulation.
#include "sim/programs/uptime.h"

#include "sim/programs/runtimeTypes.h"
#include "sim/types.h"

namespace cl::sim {

static base::Array<double> pruneIntervals(base::Opt<base::Array<double>> ivs, double minEnd);
static base::Array<double> unionWith(base::Array<double> ivs, double start, double end);
static double coveredInWindow(base::Array<double> u, double lo, double hi);
static double maxOccupancyInWindow(base::Array<double> u, double W);

/**
 * Hard runtime uptime limits per unit across all sources (spec v3 / invariants.md).
 * Every limit is checked over every rolling window `[t - W, t)` ending at any tick `t`.
 */
base::Record<base::Ref<UptimeRule>, UptimeBucket> UPTIME_RULES() {
  static thread_local const base::Record<base::Ref<UptimeRule>, UptimeBucket> value = {
      {UptimeBucket::immunity, base::make<UptimeRule>({.windowSeconds = 12, .maxShare = 0.3})},
      {UptimeBucket::stealth, base::make<UptimeRule>({.windowSeconds = 12, .maxShare = 0.35})},
      {UptimeBucket::true_sight, base::make<UptimeRule>({.windowSeconds = 15, .maxShare = 0.4})},
      {UptimeBucket::damage_reduction, base::make<UptimeRule>({.windowSeconds = 12, .maxShare = 0.45})},
      {UptimeBucket::cc_received, base::make<UptimeRule>({.windowSeconds = 10, .maxShare = 0.4})},
      {UptimeBucket::cc_dealt, base::make<UptimeRule>({.windowSeconds = 10, .maxShare = 0.45})},
  };
  return value;
}

base::Array<UptimeBucket> UPTIME_BUCKETS() {
  static thread_local const base::Array<UptimeBucket> value = {
      UptimeBucket::immunity,         UptimeBucket::stealth,     UptimeBucket::true_sight,
      UptimeBucket::damage_reduction, UptimeBucket::cc_received, UptimeBucket::cc_dealt,
  };
  return value;
}

/** Hard crowd-control statuses subject to the `cc_received` and `cc_dealt` rolling ceilings when hostile. */
base::Set<StatusKind> HARD_CC_UPTIME_KINDS() {
  static thread_local const base::Set<StatusKind> value = {
      StatusKind::stun,          StatusKind::airborne,  StatusKind::root,   StatusKind::silence, StatusKind::taunt,
      StatusKind::forced_attack, StatusKind::fear,      StatusKind::charm,  StatusKind::sleep,   StatusKind::suppress,
      StatusKind::polymorph,     StatusKind::time_stop, StatusKind::break_,
  };
  return value;
}

/** Maps a status application to its target-side protected bucket, or null if uncapped. */
base::Null<UptimeBucket> targetUptimeBucket(StatusKind kind, bool hostile) {
  if (kind == StatusKind::invulnerable || kind == StatusKind::untargetable || kind == StatusKind::health_floor) return UptimeBucket::immunity;
  if (kind == StatusKind::stasis) return hostile ? UptimeBucket::cc_received : UptimeBucket::immunity;
  if (kind == StatusKind::reviving) return UptimeBucket::immunity;
  if (kind == StatusKind::stealth) return UptimeBucket::stealth;
  if (kind == StatusKind::true_sight) return UptimeBucket::true_sight;
  if (kind == StatusKind::damage_reduction) return UptimeBucket::damage_reduction;
  if (hostile && HARD_CC_UPTIME_KINDS().has(kind)) return UptimeBucket::cc_received;
  return base::none;
}

static base::Array<double> pruneIntervals(base::Opt<base::Array<double>> ivs, double minEnd) {
  if (!ivs || ivs->length() == 0) return {};
  double keepFrom = 0;
  while (keepFrom < ivs->length() && (*ivs)[keepFrom + 1] <= minEnd) keepFrom += 2;
  return keepFrom == 0 ? *ivs : ivs->slice(keepFrom);
}

/** Returns a fresh sorted disjoint interval pair array representing `ivs ∪ [start, end)`. */
static base::Array<double> unionWith(base::Array<double> ivs, double start, double end) {
  if (end <= start) return ivs.slice();
  const base::Array<double> out{};
  double ns = start;
  double ne = end;
  bool inserted = false;
  for (double i = 0; i < ivs.length(); i += 2) {
    const double s = ivs[i];
    const double e = ivs[i + 1];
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

static double coveredInWindow(base::Array<double> u, double lo, double hi) {
  double sum = 0;
  for (double i = 0; i < u.length(); i += 2) {
    const double s = u[i];
    const double e = u[i + 1];
    if (e <= lo) continue;
    if (s >= hi) break;
    const double a = s > lo ? s : lo;
    const double b = e < hi ? e : hi;
    if (b > a) sum += b - a;
  }
  return sum;
}

/** Exact global maximum of `|U ∩ [t - W, t)|` over all `t`: attains max at an interval end `e_i` or `s_i + W`. */
static double maxOccupancyInWindow(base::Array<double> u, double W) {
  double best = 0;
  for (double i = 0; i < u.length(); i += 2) {
    const double start = u[i];
    const double end = u[i + 1];
    const double occEnd = coveredInWindow(u, end - W, end);
    if (occEnd > best) best = occEnd;
    const double occStart = coveredInWindow(u, start, start + W);
    if (occStart > best) best = occStart;
  }
  return best;
}

/** Maximum ticks in `[0, reqTicks]` that `e` may receive in `bucket` starting at `now` without exceeding the rolling cap. */
double allowedUptimeTicks(base::Ref<Entity> e, UptimeBucket bucket, double now, double reqTicks, double tickRate) {
  if (reqTicks <= 0) return 0;
  const auto rule = UPTIME_RULES()[bucket];
  const double W = base::max(1, base::round(rule->windowSeconds * tickRate));
  const double M = base::max(1, base::floor(W * rule->maxShare + 1e-9));
  const auto ivs = pruneIntervals(e->uptime.get(bucket), now - W);
  // Existing active overlap from `now` forward is already counted; never exceed M total new+existing ticks in window.
  double hi = base::min(reqTicks, M);
  // If `ivs` already extends past `now`, an overlapping refresh up to that existing end adds 0 occupancy.
  double alreadyCoveredEnd = now;
  for (double i = 0; i < ivs.length(); i += 2) {
    if (ivs[i] <= now && ivs[i + 1] > alreadyCoveredEnd) alreadyCoveredEnd = ivs[i + 1];
  }
  const double free = base::min(reqTicks, base::max(0, alreadyCoveredEnd - now));
  if (hi < free) hi = free;
  if (maxOccupancyInWindow(unionWith(ivs, now, now + hi), W) <= M) return hi;
  double lo = free;
  if (lo > 0 && maxOccupancyInWindow(unionWith(ivs, now, now + lo), W) > M) lo = 0;
  while (lo < hi) {
    const double mid = base::shr(lo + hi + 1, 1);
    if (maxOccupancyInWindow(unionWith(ivs, now, now + mid), W) <= M)
      lo = mid;
    else
      hi = mid - 1;
  }
  return lo;
}

/** Commits `[now, now + ticks)` into `e.uptime[bucket]` and prunes expired history outside the rolling window. */
void commitUptimeTicks(base::Ref<Entity> e, UptimeBucket bucket, double now, double ticks, double tickRate) {
  if (ticks <= 0) return;
  const auto rule = UPTIME_RULES()[bucket];
  const double W = base::max(1, base::round(rule->windowSeconds * tickRate));
  const auto pruned = pruneIntervals(e->uptime.get(bucket), now - W);
  e->uptime.set(bucket, unionWith(pruned, now, now + ticks));
}

/**
 * Trims future reserved uptime past `now` when no status of `bucket` remains active on `e`
 * (e.g., stealth broken early by attacking, CC cleansed early, or unit died).
 */
void trimUptimeAt(base::Ref<Entity> e, UptimeBucket bucket, double now) {
  const auto ivs = e->uptime.get(bucket);
  if (!ivs || ivs->length() == 0) return;
  bool changed = false;
  for (double i = 0; i < ivs->length(); i += 2) {
    if ((*ivs)[i + 1] > now) {
      changed = true;
      break;
    }
  }
  if (!changed) return;
  const base::Array<double> out{};
  for (double i = 0; i < ivs->length(); i += 2) {
    const double s = (*ivs)[i];
    const double end = (*ivs)[i + 1] > now ? now : (*ivs)[i + 1];
    if (end > s) out.push(s, end);
  }
  if (out.length() == 0)
    e->uptime.del(bucket);
  else
    e->uptime.set(bucket, out);
}

/** Observed covered ticks in `[now - windowTicks, now)` for diagnostics and invariant tests. */
double observedUptimeTicks(base::Ref<Entity> e, UptimeBucket bucket, double now, double tickRate) {
  const auto ivs = e->uptime.get(bucket);
  if (!ivs || ivs->length() == 0) return 0;
  const double W = base::max(1, base::round(UPTIME_RULES()[bucket]->windowSeconds * tickRate));
  return coveredInWindow(*ivs, now - W, now);
}

}  // namespace cl::sim
