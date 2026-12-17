// Mode / enum switch steps for blocks whose behaviour branches on an enum parameter
// (damage type including Override true damage, % target Integrity modes, echo damage source, cleanse scope).
#pragma once

#include "base/base.h"
#include "sim/programs/types.h"
#include "sim/shop/format.h"
#include "sim/shop/tree.h"
#include "sim/shop/types.h"

namespace cl::sim {

/** Emits mode-switch steps for damage types, % target Integrity, echo sources, and cleanse scope. */
void stepBlockModes(base::Ref<CompiledShopBase> base_, double progIndex, base::Ref<ProgramDef> def, base::Array<base::Ref<VisitedNode>> visited,
                    base::Array<base::Ref<CatalogueStep>> out);

}  // namespace cl::sim
