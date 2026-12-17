// Ground (cc.ground): prevents all mobility Programs (dash, leap, blink, teleport, grapple, swap, portal).
#include "sim/programs/blocks/ground.h"
#include "sim/programs/api.h"
#include "sim/programs/blocks/common.h"
#include "sim/programs/status.h"
#include "sim/programs/types.h"

namespace cl::sim {

base::Ref<BlockSpec> ccGround() {
  static thread_local const base::Ref<BlockSpec> value = base::make<BlockSpec>({
      .id = "cc.ground",
      .axis = "cc",
      .tier = 2,
      .category = Category::effect,
      .status = BlockStatus::done,
      .summary = "Prevents the target from casting any mobility Program (dash, leap, blink, teleport, grapple, swap or portal).",
      .note = "Reduced by Control resilience. Counterplay: the unit can still walk, attack and cast non-mobility defensive or offensive Programs, "
              "and cleanse removes it.",
      .hostile = true,
      .params = {{"seconds", seconds(0.5, 8, "Duration.", 2.5)}},
      .slots = {},
      .resolve =
          [](base::Ref<Rt> rt, base::Ref<CNode> n, base::Ref<FxCtx> c, base::Ref<Exec> x) {
            const auto t = liveUnit(rt, c->targetId);
            if (!t || !controllable(*t)) return;
            addStatus(rt, x, n, *t, StatusKind::ground,
                      base::make<StatusOptions>({
                          .value = 1,
                          .ticks = ccTicks(*t, holdTicks(rt, c, n->p["seconds"].asNumber())),
                      }));
          },
      .value = [](base::Ref<Pricer> pr, base::Ref<CNode> n,
                  base::Ref<PriceEnv> env) { return pr->k("groundPerSecond") * appliedSeconds(pr, n->p["seconds"].asNumber(), env); },
      .lock =
          [](base::Ref<Pricer> pr, base::Ref<CNode> n, base::Opt<base::Ref<PriceEnv>> env) {
            const double need = env && env->every > 0 ? env->every : pr->k("lockSeconds");
            return 0.35 * base::min(1, n->p["seconds"].asNumber() / need);
          },
      .sustainable = true,
  });
  return value;
}

}  // namespace cl::sim
