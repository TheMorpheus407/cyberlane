// Unified post-use Program sell lock (invariant: The lock).
// Tracks dependent Augments per locked Program, validates strict AST-preserving monotonic upgrades,
// and computes per-Program and per-Augment lock expiry ticks.
#pragma once

#include <string>
#include "base/base.h"

namespace cl::sim {

struct MatchContext;
struct CompiledProgram;
struct World;

/**
 * Set of Augment IDs whose purchased level affects `prog`'s power or synergy price.
 * Locking a used Program also locks these Augments from dropping below their snapshotted level,
 * while unrelated unlocked Augments remain freely sellable in the same atomic commit.
 */
base::Set<std::string> dependentAugments(base::Ref<CompiledProgram> prog);

/**
 * Latest tick until which each equipped Program id of `seat` is locked from being sold, downgraded, or swapped:
 * covers `player.usedLocks` plus any live cast, channel, borrowed copy, delayed effect, projectile, finite status,
 * summon, ward, or finite zone of that Program.
 */
base::Map<std::string, double> programSellLockUntil(base::Ref<World> world, double seat);

struct LockedAugmentFloorsResult {
  double minLevel;
  double until;
  std::string programName;
};
CL_FIELDS(LockedAugmentFloorsResult, minLevel, until, programName);

/**
 * Per-Augment lock state derived from active `usedLocks`: maps each locked Augment ID to the minimum level
 * it must retain and the tick until which that lock lasts (plus the owning Program's name).
 */
base::Map<std::string, base::Ref<LockedAugmentFloorsResult>> lockedAugmentFloors(base::Ref<World> world, double seat);

/**
 * True iff `nextProg` is a strict in-place upgrade of locked `cur`: leaves every block, enum, mode, and numeric
 * capability unchanged or stronger AND leaves standalone value non-decreasing at `augments`.
 */
bool isLockedProgramUpgrade(base::Ref<MatchContext> ctx, base::Record<double> augments, base::Ref<CompiledProgram> cur,
                            base::Ref<CompiledProgram> nextProg);

}  // namespace cl::sim
