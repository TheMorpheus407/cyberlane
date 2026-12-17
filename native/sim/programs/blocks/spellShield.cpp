// Spell shield (def.spell_shield): blocks the next hostile Program activation(s) hitting the unit.
#include "sim/programs/blocks/spellShield.h"

#include "sim/programs/api.h"
#include "sim/programs/blocks/common.h"
#include "sim/programs/status.h"
#include "sim/programs/types.h"

namespace cl::sim {

base::Ref<BlockSpec> defSpellShield() {
  static thread_local const base::Ref<BlockSpec> value = base::make<BlockSpec>({
      .id = "def.spell_shield",
      .axis = "def",
      .tier = 2,
      .category = Category::effect,
      .status = BlockStatus::done,
      .summary = "Blocks the next hostile Program or Daemon activation(s) hitting the unit for a duration.",
      .note = "One charge negates every effect of a single hostile activation landing on the unit (both damage and crowd control). "
              "Counterplay: basic attacks do not consume it, so strip the shield with a low-cost poke Program before committing hard "
              "control or burst, or wait out its window.",
      .helpful = true,
      .params =
          {
              {"charges", base::make<ParamSpecNumber>({.kind = ParamSpecTag::number,
                                                       .min = 1,
                                                       .max = 3,
                                                       .def = 1,
                                                       .integer = true,
                                                       .unit = "",
                                                       .doc = "Hostile Program activations negated before the shield breaks."})},
              {"seconds", seconds(0.5, 15, "Duration.", 3)},
          },
      .slots = {},
      .resolve =
          [=](base::Ref<Rt> rt, base::Ref<CNode> n, base::Ref<FxCtx> c, base::Ref<Exec> x) {
            const auto t = liveUnit(rt, c->targetId);
            if (!t || !controllable(*t)) return;
            addStatus(rt, x, n, *t, StatusKind::spell_shield,
                      base::make<StatusOptions>({
                          .value = n->p["charges"].asNumber(),
                          .ticks = holdTicks(rt, c, n->p["seconds"].asNumber()),
                      }));
          },
      .value =
          [=](base::Ref<Pricer> pr, base::Ref<CNode> n, base::Ref<PriceEnv> /*env*/) {
            const double charges = n->p["charges"].asNumber();
            const double secs = n->p["seconds"].asNumber();
            // Priced as if always timed perfectly (spec v3 section 8); longer windows cover more of a fight.
            const double window = pr->sustained ? 1 : 0.65 + 0.35 * base::min(1, secs / 4);
            const double uses = pr->sustained ? pr->k("fightsPerMinute") : 1;
            return pr->k("spellShieldValue") * charges * window * uses * armourFactor(pr);
          },
      .sustainable = true,
  });
  return value;
}

}  // namespace cl::sim
