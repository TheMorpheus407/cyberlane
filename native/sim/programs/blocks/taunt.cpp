// Taunt (cc.taunt): forces the target to walk toward and basic-attack the caster while unable to cast Programs.
#include "sim/programs/blocks/taunt.h"

#include "sim/programs/api.h"
#include "sim/programs/blocks/common.h"
#include "sim/programs/status.h"
#include "sim/programs/types.h"

namespace cl::sim {

base::Ref<BlockSpec> ccTaunt() {
  static thread_local const base::Ref<BlockSpec> value = base::make<BlockSpec>({
      .id = "cc.taunt",
      .axis = "cc",
      .tier = 2,
      .category = Category::effect,
      .status = BlockStatus::done,
      .summary = "Forces the target to walk toward and basic-attack the caster, unable to cast Programs or issue orders.",
      .note = "Subject to control fatigue and Control resilience; works on camp monsters (within camp leash, capped at 2 s) and the "
              "marching Wrecker mech (capped at 2 s); pit Wrecker and Relay are excluded. Counterplay: the caster takes the taunted "
              "unit's basic attacks (dangerous against weapon carries), and cleanse or spell shield negates it.",
      .hostile = true,
      .params = {{"seconds", seconds(0.25, 4, "Duration.", 1.5)}},
      .slots = {},
      .resolve =
          [=](base::Ref<Rt> rt, base::Ref<CNode> n, base::Ref<FxCtx> c, base::Ref<Exec> x) {
            const auto t = liveUnit(rt, c->targetId);
            if (!t || !controllable(*t)) return;
            if (t->kind == EntityKind::neutral && t->campId < 0) return;
            double ticks = hardControlTicks(rt, x, n, *t, ccTicks(*t, ticksOf(rt, n->p["seconds"].asNumber())));
            if (t->kind == EntityKind::neutral || (t->kind == EntityKind::drone && t->subtype == "wrecker")) {
              ticks = base::min(ticks, ticksOf(rt, 2));
            }
            addStatus(rt, x, n, *t, StatusKind::taunt, base::make<StatusOptions>({.value = 1, .ticks = ticks, .anchorId = x->ownerId}));
          },
      .value = [=](base::Ref<Pricer> pr, base::Ref<CNode> n,
                   base::Ref<PriceEnv> env) { return pr->k("tauntPerSecond") * appliedSeconds(pr, n->p["seconds"].asNumber(), env); },
      .lock = [=](base::Ref<Pricer> pr, base::Ref<CNode> n,
                  base::Opt<base::Ref<PriceEnv>> env) { return lockShare(pr, env, n->p["seconds"].asNumber()); },
      .hold = [=](base::Ref<Pricer> pr, base::Ref<CNode> n, base::Ref<PriceEnv> env) { return appliedSeconds(pr, n->p["seconds"].asNumber(), env); },
  });
  return value;
}

}  // namespace cl::sim
