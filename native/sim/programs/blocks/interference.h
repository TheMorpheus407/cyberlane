#pragma once

#include "base/base.h"
#include "sim/context.h"
#include "sim/programs/types.h"
#include "sim/types.h"

namespace cl::sim {

/** Runtime Credit surcharge share charged on cast for the portion of a copied Program's price above `budget`. */
inline constexpr double COPY_OVER_BUDGET_SHARE = 0.25;

/**
 * Computes the runtime Credit surcharge for `rawProg` against `player`'s COMPLETE current build (Augments plus all
 * equipped Programs, including build-wide synergies) and verifies `checkBuild` legality (invariant: The copy).
 * Returns null if the copier's build cannot legally hold the copied Program.
 */
base::Null<double> priceCopyAgainstBuild(base::Ref<MatchContext> ctx, base::Ref<Player> player, base::Ref<CompiledProgram> rawProg, double budget);

/** Reprices `player.copy` against `player`'s current build; drops it and returns false if no longer legal. */
bool repriceCopy(base::Ref<MatchContext> ctx, base::Ref<Player> player);

base::Ref<BlockSpec> frmCopy();
base::Ref<BlockSpec> ccForcedAttack();
base::Ref<BlockSpec> neutralControl();

}  // namespace cl::sim
