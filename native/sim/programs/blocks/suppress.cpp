// Suppress (cc.suppress): un-cleansable hard disable ignoring Control resilience; still subject to control fatigue.
#include "sim/programs/blocks/suppress.h"

#include "sim/programs/api.h"
#include "sim/programs/blocks/common.h"
#include "sim/programs/status.h"
#include "sim/programs/types.h"

namespace cl::sim {

base::Ref<BlockSpec> ccSuppress() {
  static thread_local const base::Ref<BlockSpec> value = base::make<BlockSpec>({
      .id = "cc.suppress",
      .axis = "cc",
      .tier = 3,
      .category = Category::effect,
      .status = BlockStatus::done,
      .summary = "Locks the target down completely: cannot move, attack, cast or self-cleanse, and ignores Control resilience.",
      .note = "Subject to control fatigue on chains. Counterplay: spell shield or untargetability blocks it before it lands, "
              "and allies can interrupt the caster or protect the victim.",
      .hostile = true,
      .params = {{"seconds", seconds(0.25, 3.5, "Duration.", 1.5)}},
      .slots = {},
      .resolve =
          [=](base::Ref<Rt> rt, base::Ref<CNode> n, base::Ref<FxCtx> c, base::Ref<Exec> x) {
            const auto t = liveUnit(rt, c->targetId);
            if (!t || !controllable(*t)) return;
            // Ignores resilience (ccTicks), still respects team control fatigue (hardControlTicks).
            const double ticks = hardControlTicks(rt, x, n, *t, ticksOf(rt, n->p["seconds"].asNumber()));
            addStatus(rt, x, n, *t, StatusKind::suppress, base::make<StatusOptions>({.value = 1, .ticks = ticks}));
          },
      .value = [=](base::Ref<Pricer> pr, base::Ref<CNode> n,
                   base::Ref<PriceEnv> env) { return pr->k("suppressPerSecond") * appliedSeconds(pr, n->p["seconds"].asNumber(), env); },
      .lock = [=](base::Ref<Pricer> pr, base::Ref<CNode> n,
                  base::Opt<base::Ref<PriceEnv>> env) { return lockShare(pr, env, n->p["seconds"].asNumber()); },
      .hold = [=](base::Ref<Pricer> pr, base::Ref<CNode> n,
                  base::Ref<PriceEnv> env) { return 1.15 * appliedSeconds(pr, n->p["seconds"].asNumber(), env); },
  });
  return value;
}

}  // namespace cl::sim
