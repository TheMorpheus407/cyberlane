// Polymorph (cc.polymorph): hexes the target — no attacks, no Program casts, and slowed while still able to walk.
#include "sim/programs/blocks/polymorph.h"

#include "sim/programs/api.h"
#include "sim/programs/blocks/common.h"
#include "sim/programs/status.h"
#include "sim/programs/types.h"

namespace cl::sim {

base::Ref<BlockSpec> ccPolymorph() {
  static thread_local const base::Ref<BlockSpec> value = base::make<BlockSpec>({
      .id = "cc.polymorph",
      .axis = "cc",
      .tier = 2,
      .category = Category::effect,
      .status = BlockStatus::done,
      .summary = "Hexes the target: prevents basic attacks and Program casts while slowing its movement.",
      .note = "Subject to control fatigue and Control resilience. Counterplay: the target can still walk toward safety and dodge slow "
              "skillshots; cleanse and spell shield answer it.",
      .hostile = true,
      .params =
          {
              {"seconds", seconds(0.25, 4, "Duration.", 1.5)},
              {"slowPct", base::make<ParamSpecNumber>({
                              .kind = ParamSpecTag::number,
                              .min = 0.1,
                              .max = 0.75,
                              .def = 0.4,
                              .unit = "share",
                              .doc = "Movement speed reduction while polymorphed.",
                          })},
          },
      .slots = {},
      .resolve =
          [=](base::Ref<Rt> rt, base::Ref<CNode> n, base::Ref<FxCtx> c, base::Ref<Exec> x) {
            const auto t = liveUnit(rt, c->targetId);
            if (!t || !controllable(*t)) return;
            const double ticks = hardControlTicks(rt, x, n, *t, ccTicks(*t, ticksOf(rt, n->p["seconds"].asNumber())));
            addStatus(rt, x, n, *t, StatusKind::polymorph, base::make<StatusOptions>({.value = n->p["slowPct"].asNumber(), .ticks = ticks}));
          },
      .value =
          [=](base::Ref<Pricer> pr, base::Ref<CNode> n, base::Ref<PriceEnv> env) {
            const double secs = appliedSeconds(pr, n->p["seconds"].asNumber(), env);
            return (pr->k("polymorphPerSecond") + pr->k("slowPerSecond") * n->p["slowPct"].asNumber() * 0.4) * secs;
          },
      .lock = [=](base::Ref<Pricer> pr, base::Ref<CNode> n,
                  base::Opt<base::Ref<PriceEnv>> env) { return 0.7 * n->p["slowPct"].asNumber() * lockShare(pr, env, n->p["seconds"].asNumber()); },
      .hold = [=](base::Ref<Pricer> pr, base::Ref<CNode> n,
                  base::Ref<PriceEnv> env) { return 0.75 * appliedSeconds(pr, n->p["seconds"].asNumber(), env); },
  });
  return value;
}

}  // namespace cl::sim
