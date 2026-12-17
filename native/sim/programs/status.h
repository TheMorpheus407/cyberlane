// Statuses: everything that sits on a unit for a while (control, buffs, shields, damage over time, stacks).
// All statuses of a match live in `world.statuses` in creation order. A unit's current stats are derived from
// its base stats and its statuses whenever the set changes; nothing is snapshotted beyond what a status stores.
#pragma once

#include "base/base.h"
#include "sim/programs/derive.h"
#include "sim/programs/runtimeTypes.h"
#include "sim/programs/statusHooks.h"
#include "sim/programs/types.h"
#include "sim/types.h"

namespace cl::sim {

/** Stats that `st.buff` and `st.debuff` may change (compute is Augment-only under base-stats-only scaling). */
base::Array<std::string> BUFF_STATS();

struct StatusOptions {
  double value;
  /** Duration in ticks; FOREVER for standing statuses. */
  double ticks;
  base::Opt<std::string> stat = base::none;
  /** Identity for refreshing. Default: owner, Program, node and kind, so each block refreshes its own status. */
  base::Opt<std::string> key = base::none;
  /** dot, hot: ticks between pulses. */
  base::Opt<double> interval = base::none;
  base::Opt<base::Ref<FxCtx>> c = base::none;
  base::Opt<double> ax = base::none;
  base::Opt<double> ay = base::none;
  base::Opt<double> anchorId = base::none;
};
CL_FIELDS(StatusOptions, value, ticks, stat, key, interval, c, ax, ay, anchorId);

void markDirty(base::Ref<Rt> rt, double id);

/** Statuses of one unit with a given key, or undefined. */
base::Opt<base::Ref<Status>> findStatus(base::Ref<Rt> rt, double targetId, std::string key);

base::Set<std::string> CLEANSE_CC_KINDS();
base::Set<std::string> CLEANSE_ALL_EXTRA();

/** True while a unit refuses new hostile crowd control (stasis or post-cleanse CC immunity). */
bool isCcImmune(base::Ref<Entity> e);

/**
 * Puts a status on a unit. Stacking policy (one rule for every kind): an application with the same key on the
 * same unit replaces the earlier one, value and duration both. Different keys coexist; how they combine is
 * decided in `deriveStats` (strongest slow, strongest haste, sums for everything else).
 * Enforces explicit objective immunities (Pit Boss Wrecker) and hard rolling-window uptime ceilings.
 */
base::Ref<Status> addStatus(base::Ref<Rt> rt, base::Ref<Exec> x, base::Ref<CNode> n, base::Ref<Entity> target, StatusKind kind,
                            base::Ref<StatusOptions> o);

/**
 * Reduces finite crowd-control durations by the target's Control resilience (`e.resilience` in percentage points,
 * 0..50). Airborne knock-ups and suppresses bypass this helper so they retain their counterplay.
 */
double ccTicks(base::Ref<Entity> target, double ticks);

/**
 * Control fatigue, a rule and not a price: hard control on an Operative lasts shorter when it follows hard
 * control closely. The unit carries a visible "fatigue" marker counting recent hard controls; each chained
 * control lasts `controlFatigueFactor^count` times its length. Returns the ticks the control lasts.
 */
double hardControlTicks(base::Ref<Rt> rt, base::Ref<Exec> x, base::Ref<CNode> n, base::Ref<Entity> target, double ticks);

/** Removes every status that matches; the units concerned get their stats derived again. */
void removeStatuses(base::Ref<Rt> rt, base::Fn<bool(base::Ref<Status> s)> match);

/** Drops all statuses of a unit (it died). Standing statuses return with the owner (runtime.ts). */
void clearStatusesOf(base::Ref<Rt> rt, base::Ref<Entity> e);

}  // namespace cl::sim
