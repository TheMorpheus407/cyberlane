// Cleanse (def.cleanse): removes hostile crowd control and optionally debuffs, with optional brief CC immunity.
#include "sim/programs/blocks/cleanse.h"

#include "sim/programs/api.h"
#include "sim/programs/blocks/common.h"
#include "sim/programs/status.h"
#include "sim/programs/statusHooks.h"
#include "sim/programs/types.h"

namespace cl::sim {

base::Ref<BlockSpec> defCleanse() {
  static thread_local const base::Ref<BlockSpec> value = base::make<BlockSpec>({
      .id = "def.cleanse",
      .axis = "def",
      .tier = 2,
      .category = Category::effect,
      .status = BlockStatus::done,
      .summary = "Immediately removes hostile crowd control (or all hostile debuffs) from the target, and may grant brief CC immunity.",
      .note = "Self-usable while stunned, silenced or rooted. Counterplay: never removes knock-ups (cc.airborne), suppresses (cc.suppress) "
              "or stasis; once spent, follow-up control lands normally while it recharges.",
      .helpful = true,
      .params =
          {
              {"scope", base::make<ParamSpecEnum>({
                            .kind = ParamSpecTag::enum_,
                            .values = {"cc", "all"},
                            .def = "cc",
                            .doc = "cc = crowd control only; all = also removes debuffs, DoTs, vulnerability, reveals and heal reduction.",
                        })},
              {"immuneSeconds", seconds(0, 3, "Optional crowd-control immunity after cleansing.", 0)},
          },
      .slots = {},
      .resolve =
          [=](base::Ref<Rt> rt, base::Ref<CNode> n, base::Ref<FxCtx> c, base::Ref<Exec> x) {
            const auto t = liveUnit(rt, c->targetId);
            if (!t || !controllable(*t)) return;
            cleanseStatuses(rt, *t, *base::enumFrom<CleanseStatusesScope>(n->p["scope"].asString()));
            const double imm = n->p["immuneSeconds"].asNumber();
            if (imm > 0) {
              addStatus(rt, x, n, *t, StatusKind::cc_immune, base::make<StatusOptions>({.value = 1, .ticks = ticksOf(rt, imm)}));
            }
          },
      .value =
          [=](base::Ref<Pricer> pr, base::Ref<CNode> n, base::Ref<PriceEnv> /*env*/) {
            const double allBonus = n->p["scope"].asString() == "all" ? pr->k("cleanseAllBonus") : 0;
            const double imm = n->p["immuneSeconds"].asNumber() * pr->k("cleanseImmunePerSecond");
            return (pr->k("cleanseBase") + allBonus + imm) * armourFactor(pr);
          },
  });
  return value;
}

}  // namespace cl::sim
