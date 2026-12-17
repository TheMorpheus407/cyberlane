// Hard runtime uptime ceilings per unit across all sources (active, passive, periodic, scaled, or copied).
// Enforced directly inside `addStatus()` via exact sliding-window interval unions so no build or ally combo
// can exceed the protected window share, regardless of price or cooldown manipulation.
#pragma once

#include "base/base.h"

namespace cl::sim {

struct Entity;
CL_ENUM_DECLARED(StatusKind);

CL_ENUM(UptimeBucket, immunity, stealth, true_sight, damage_reduction, cc_received, cc_dealt);

struct UptimeRule {
  /** Rolling window length in seconds. */
  double windowSeconds;
  /** Maximum share (0..1) of any rolling window of length `windowSeconds` that this bucket may cover. */
  double maxShare;
};
CL_FIELDS(UptimeRule, windowSeconds, maxShare);

/**
 * Hard runtime uptime limits per unit across all sources (spec v3 / invariants.md).
 * Every limit is checked over every rolling window `[t - W, t)` ending at any tick `t`.
 */
base::Record<base::Ref<UptimeRule>, UptimeBucket> UPTIME_RULES();

base::Array<UptimeBucket> UPTIME_BUCKETS();

/** Hard crowd-control statuses subject to the `cc_received` and `cc_dealt` rolling ceilings when hostile. */
base::Set<StatusKind> HARD_CC_UPTIME_KINDS();

/** Maps a status application to its target-side protected bucket, or null if uncapped. */
base::Null<UptimeBucket> targetUptimeBucket(StatusKind kind, bool hostile);

/** Maximum ticks in `[0, reqTicks]` that `e` may receive in `bucket` starting at `now` without exceeding the rolling cap. */
double allowedUptimeTicks(base::Ref<Entity> e, UptimeBucket bucket, double now, double reqTicks, double tickRate);

/** Commits `[now, now + ticks)` into `e.uptime[bucket]` and prunes expired history outside the rolling window. */
void commitUptimeTicks(base::Ref<Entity> e, UptimeBucket bucket, double now, double ticks, double tickRate);

/**
 * Trims future reserved uptime past `now` when no status of `bucket` remains active on `e`
 * (e.g., stealth broken early by attacking, CC cleansed early, or unit died).
 */
void trimUptimeAt(base::Ref<Entity> e, UptimeBucket bucket, double now);

/** Observed covered ticks in `[now - windowTicks, now)` for diagnostics and invariant tests. */
double observedUptimeTicks(base::Ref<Entity> e, UptimeBucket bucket, double now, double tickRate);

}  // namespace cl::sim
