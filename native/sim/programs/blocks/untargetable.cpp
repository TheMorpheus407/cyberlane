// Untargetability (def.untargetable): cannot be targeted or newly hit by attacks, skillshots or areas, and disjoints homing shots.
#include "sim/programs/blocks/untargetable.h"

#include "sim/programs/api.h"
#include "sim/programs/blocks/common.h"
#include "sim/programs/status.h"
#include "sim/programs/types.h"

namespace cl::sim {

base::Ref<BlockSpec> defUntargetable() {
  static thread_local const base::Ref<BlockSpec> value = base::make<BlockSpec>({
      .id = "def.untargetable",
      .axis = "def",
      .tier = 2,
      .category = Category::effect,
      .status = BlockStatus::done,
      .summary = "Makes the unit untargetable: drops in-flight homing projectiles and evades new attacks, skillshots and areas.",
      .note = "Counterplay: damage over time and tethers already attached before activation still tick; enemies track the unit's position "
              "and punish the moment untargetability expires.",
      .helpful = true,
      .params = {{"seconds", seconds(0.25, 4, "Duration.", 1)}},
      .slots = {},
      .resolve =
          [=](base::Ref<Rt> rt, base::Ref<CNode> n, base::Ref<FxCtx> c, base::Ref<Exec> x) {
            const auto t = liveUnit(rt, c->targetId);
            if (!t || !controllable(*t)) return;
            addStatus(rt, x, n, *t, StatusKind::untargetable,
                      base::make<StatusOptions>({.value = 1, .ticks = ticksOf(rt, n->p["seconds"].asNumber())}));
          },
      .value =
          [=](base::Ref<Pricer> pr, base::Ref<CNode> n, base::Ref<PriceEnv> env) {
            const double secs = n->p["seconds"].asNumber();
            pr->addUptime(PricerAddUptimeBucket::immune, secs * 0.85, env);
            return (pr->k("untargetableBase") + pr->k("untargetablePerSecond") * secs) * armourFactor(pr);
          },
  });
  return value;
}

}  // namespace cl::sim
