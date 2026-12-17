// Healing reduction (st.heal_reduction): reduces incoming Integrity heals, life drain and natural regeneration
// by a share for a duration.
// Counterplay: base fountain regeneration is unaffected; shields are unaffected; `def.cleanse` (scope `all`) removes it.
#include "sim/programs/blocks/healReduction.h"
#include "sim/programs/api.h"
#include "sim/programs/blocks/common.h"
#include "sim/programs/status.h"
#include "sim/programs/types.h"

namespace cl::sim {

base::Ref<BlockSpec> stHealReduction() {
  static thread_local const base::Ref<BlockSpec> value = base::make<BlockSpec>({
      .id = "st.heal_reduction",
      .axis = "st",
      .tier = 2,
      .category = Category::effect,
      .status = BlockStatus::done,
      .summary = "Cuts Integrity healing, life drain and natural regeneration on the target by a share for a duration.",
      .note = "Counterplay: shields and base fountain regeneration are unaffected; `def.cleanse` (scope `all`) clears it. "
              "Multiple reductions do not stack: the strongest applies (capped at 85%).",
      .hostile = true,
      .params =
          {
              {"pct", base::make<ParamSpecNumber>({.kind = ParamSpecTag::number,
                                                   .min = 0.1,
                                                   .max = 0.8,
                                                   .def = 0.4,
                                                   .unit = "share",
                                                   .doc = "Share of healing removed (0.4 = 40% less healing)."})},
              {"seconds", seconds(1, 15, "Duration.", 4)},
          },
      .slots = {},
      .resolve =
          [](base::Ref<Rt> rt, base::Ref<CNode> n, base::Ref<FxCtx> c, base::Ref<Exec> x) {
            const auto t = liveUnit(rt, c->targetId);
            if (!t || !controllable(*t)) return;
            addStatus(rt, x, n, *t, StatusKind::heal_reduction,
                      base::make<StatusOptions>({.value = n->p["pct"].asNumber(), .ticks = holdTicks(rt, c, n->p["seconds"].asNumber())}));
          },
      .value =
          [](base::Ref<Pricer> pr, base::Ref<CNode> n, base::Ref<PriceEnv> env) {
            return pr->k("healReductionPerSecond") * n->p["pct"].asNumber() * appliedSeconds(pr, n->p["seconds"].asNumber(), env);
          },
      .sustainable = true,
  });
  return value;
}

}  // namespace cl::sim
