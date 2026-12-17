// The price function P(E): one pure price for a whole build (Augments, Programs, and retained Programs),
// orchestrating standing stats (stats.ts), per-Program passes (pass.ts), and cross-build synergies (synergy.ts).
#pragma once

#include "base/base.h"
#include "sim/pricing/pass.h"
#include "sim/pricing/stats.h"
#include "sim/programs/types.h"

namespace cl::sim {

/**
 * P(E) with its breakdown. `equipped` are the equipped Programs; `kept` are Programs no longer equipped that
 * still fund live sustained effects. Both are part of E and priced the same way. Innate Programs are excluded.
 */
base::Ref<PriceBreakdown> priceBuild(base::Ref<PriceContext> pc, base::Record<double> augments, base::Array<base::Ref<CompiledProgram>> equipped,
                                     base::Array<base::Ref<CompiledProgram>> kept = base::Array<base::Ref<CompiledProgram>>{},
                                     base::Opt<base::Ref<PriceBuildCache>> cache = base::none, bool totalOnly = false);

}  // namespace cl::sim
