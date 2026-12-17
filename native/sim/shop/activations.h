// Activation mode switching (active/channel/toggle/passive + recast/stages) and recharge/cost source steps.
#pragma once

#include "base/base.h"
#include "sim/programs/types.h"
#include "sim/shop/format.h"
#include "sim/shop/tree.h"
#include "sim/shop/types.h"

namespace cl::sim {

/** Emits activation mode switches, recast/stage additions, cost/charge additions, and recharge source additions. */
void stepActivationsAndSources(base::Ref<CompiledShopBase> base_, double progIndex, base::Ref<ProgramDef> def,
                               base::Array<base::Ref<VisitedNode>> visited, base::Array<base::Ref<CatalogueStep>> out);

}  // namespace cl::sim
