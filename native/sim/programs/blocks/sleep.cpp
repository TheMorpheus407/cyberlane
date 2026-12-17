// Sleep (cc.sleep): full hard disable that breaks immediately on taking Integrity damage.
#include "sim/programs/blocks/sleep.h"
#include "sim/programs/api.h"
#include "sim/programs/blocks/common.h"
#include "sim/programs/status.h"
#include "sim/programs/types.h"

namespace cl::sim {

base::Ref<BlockSpec> ccSleep() {
  static thread_local const base::Ref<BlockSpec> value = base::make<BlockSpec>({
      .id = "cc.sleep",
      .axis = "cc",
      .tier = 2,
      .category = Category::effect,
      .status = BlockStatus::done,
      .summary = "Puts the target to sleep (no movement, attacks or casts) until the duration ends or it takes Integrity damage.",
      .note = "Subject to control fatigue and Control resilience. Counterplay: any Integrity damage (including stray Drones or DoT ticks) "
              "wakes the unit immediately; cleanse also removes it.",
      .hostile = true,
      .params = {{"seconds", seconds(0.5, 6, "Maximum sleep duration if undisturbed.", 3)}},
      .slots = {},
      .resolve =
          [](base::Ref<Rt> rt, base::Ref<CNode> n, base::Ref<FxCtx> c, base::Ref<Exec> x) {
            const auto t = liveUnit(rt, c->targetId);
            if (!t || !controllable(*t)) return;
            const double ticks = hardControlTicks(rt, x, n, *t, ccTicks(*t, ticksOf(rt, n->p["seconds"].asNumber())));
            addStatus(rt, x, n, *t, StatusKind::sleep, base::make<StatusOptions>({.value = 1, .ticks = ticks}));
          },
      .value = [](base::Ref<Pricer> pr, base::Ref<CNode> n,
                  base::Ref<PriceEnv> env) { return pr->k("sleepPerSecond") * appliedSeconds(pr, n->p["seconds"].asNumber(), env); },
      .lock = [](base::Ref<Pricer> pr, base::Ref<CNode> n,
                 base::Opt<base::Ref<PriceEnv>> env) { return lockShare(pr, env, n->p["seconds"].asNumber()); },
      .hold =
          [](base::Ref<Pricer> pr, base::Ref<CNode> n, base::Ref<PriceEnv> env) {
            // Only holds for one follow-up burst before waking on damage, capped around 1.2 s of guaranteed follow-up.
            return base::min(1.2, appliedSeconds(pr, n->p["seconds"].asNumber(), env)) * 0.7;
          },
  });
  return value;
}

}  // namespace cl::sim
