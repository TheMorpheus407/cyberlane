// Per-Program step generation: numeric parameters, universal stat scaling on amounts and valued numeric
// parameters, proc share, block additions/removals, and full Program removal — every candidate validated
// incrementally and priced by P(E).
#pragma once

#include <string>

#include "base/base.h"
#include "sim/pricing/stats.h"
#include "sim/shop/format.h"
#include "sim/shop/types.h"
#include "sim/systems/commands.h"

namespace cl::sim {

/** True if `step` on a post-use locked Program is refused by `programSellLocked` (removes, downgrades, or swaps blocks). */
bool isStepBlockedBySellLock(base::Ref<CatalogueStep> step);

/** Annotates `step` with post-use lock metadata when `lockSeconds > 0` and the step is blocked by the sell lock. */
base::Ref<CatalogueStep> applySellLockToStep(base::Ref<CatalogueStep> step, double lockSeconds);

base::Null<base::Ref<CatalogueStep>> removeProgramStep(base::Ref<CompiledShopBase> base_, double progIndex);

/** Computes all valid steps for one Program using an already-compiled build context. */
base::Null<base::Ref<ProgramCatalogue>> programCatalogueFromBase(base::Ref<CompiledShopBase> base_, double progIndex, base::Ref<CatalogueData> data,
                                                                 base::Opt<base::Ref<CatalogueOptions>> options = base::none);

/** Computes all valid steps (params, scaling, proc, block adds/removes, and full removal) for one Program. */
base::Null<base::Ref<ProgramCatalogue>> programCatalogue(base::Ref<PriceContext> pc, base::Ref<BuildRequest> build, std::string programId,
                                                         base::Ref<CatalogueData> data, base::Opt<base::Ref<CatalogueOptions>> options = base::none);

}  // namespace cl::sim
