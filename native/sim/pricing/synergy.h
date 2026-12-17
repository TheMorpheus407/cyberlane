// Cross-build pricing synergies: recharge boosts, control chains, burst, convex uptime surcharges, echo, on-hit, and lifesteal.
#pragma once

#include "base/base.h"
#include "sim/pricing/pass.h"
#include "sim/pricing/stats.h"
#include "sim/programs/runtimeTypes.h"

namespace cl::sim {

double applySynergies(base::Ref<PriceContext> pc, base::Ref<Standing> fightStats, base::Array<base::Ref<ProgramPass>> passes,
                      base::Array<base::Ref<ProgramPrice>> progPrices, base::Array<base::Ref<PriceLine>> lines, bool detailed);

}  // namespace cl::sim
