// Stasis (def.stasis): invulnerable and untargetable for a duration, unable to act or move.
#include "sim/programs/blocks/stasis.h"

#include "sim/programs/api.h"
#include "sim/programs/blocks/common.h"
#include "sim/programs/status.h"
#include "sim/programs/types.h"
#include "sim/systems/orders.h"

namespace cl::sim {

base::Ref<BlockSpec> defStasis() {
  static thread_local const base::Ref<BlockSpec> value = base::make<BlockSpec>({
      .id = "def.stasis",
      .axis = "def",
      .tier = 2,
      .category = Category::effect,
      .status = BlockStatus::done,
      .summary = "Locks the unit in golden stasis: invulnerable and untargetable, unable to move, attack or cast.",
      .note = "Drops in-flight homing projectiles and cancels active casts, channels and displacements. Counterplay: immobilises the unit "
              "in a known spot for the full duration, letting enemies surround it and time traps, zones or skillshots for the exact tick it ends.",
      .helpful = true,
      .params = {{"seconds", seconds(0.5, 5, "Duration.", 2.5)}},
      .slots = {},
      .resolve =
          [=](base::Ref<Rt> rt, base::Ref<CNode> n, base::Ref<FxCtx> c, base::Ref<Exec> x) {
            const auto t = liveUnit(rt, c->targetId);
            if (!t || !controllable(*t)) return;
            t->dispTicks = 0;
            clearOrder(*t);
            addStatus(rt, x, n, *t, StatusKind::stasis, base::make<StatusOptions>({.value = 1, .ticks = ticksOf(rt, n->p["seconds"].asNumber())}));
          },
      .value =
          [=](base::Ref<Pricer> pr, base::Ref<CNode> n, base::Ref<PriceEnv> env) {
            const double secs = n->p["seconds"].asNumber();
            pr->addUptime(PricerAddUptimeBucket::immune, secs * 0.75, env);
            // Reactive defence priced as if always timed perfectly (spec v3 section 8).
            return (pr->k("stasisBase") + pr->k("stasisPerSecond") * secs) * armourFactor(pr);
          },
  });
  return value;
}

}  // namespace cl::sim
