// Break (cc.break): suspends the target Operative's passive Programs (Daemons) for a duration (spec v3 section 7).
#include "sim/programs/blocks/break.h"
#include "sim/programs/api.h"
#include "sim/programs/blocks/common.h"
#include "sim/programs/status.h"
#include "sim/programs/types.h"

namespace cl::sim {

base::Ref<BlockSpec> ccBreak() {
  static thread_local const base::Ref<BlockSpec> value = base::make<BlockSpec>({
      .id = "cc.break",
      .axis = "cc",
      .tier = 2,
      .category = Category::effect,
      .status = BlockStatus::done,
      .summary = "Suspends the target Operative's passive Programs (Daemons): triggers do not fire and standing passive bonuses pause.",
      .note = "Reduced by Control resilience (spec v3 section 7). Counterplay: active Programs, basic attacks and body Augments keep working "
              "normally; cleanse removes Break immediately.",
      .hostile = true,
      .params = {{"seconds", seconds(0.5, 10, "Duration.", 3)}},
      .slots = {},
      .resolve =
          [](base::Ref<Rt> rt, base::Ref<CNode> n, base::Ref<FxCtx> c, base::Ref<Exec> x) {
            const auto t = liveUnit(rt, c->targetId);
            if (!t || !controllable(*t)) return;
            addStatus(rt, x, n, *t, StatusKind::break_,
                      base::make<StatusOptions>({
                          .value = 1,
                          .ticks = ccTicks(*t, ticksOf(rt, n->p["seconds"].asNumber())),
                      }));
          },
      .value = [](base::Ref<Pricer> pr, base::Ref<CNode> n,
                  base::Ref<PriceEnv> env) { return pr->k("breakPerSecond") * appliedSeconds(pr, n->p["seconds"].asNumber(), env); },
  });
  return value;
}

}  // namespace cl::sim
