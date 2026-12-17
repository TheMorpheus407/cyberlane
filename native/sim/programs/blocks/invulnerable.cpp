// Invulnerability (def.invulnerable): blocks all incoming damage while allowing movement, attacks and casts.
#include "sim/programs/blocks/invulnerable.h"

#include "sim/programs/api.h"
#include "sim/programs/blocks/common.h"
#include "sim/programs/status.h"
#include "sim/programs/types.h"

namespace cl::sim {

base::Ref<BlockSpec> defInvulnerable() {
  static thread_local const base::Ref<BlockSpec> value = base::make<BlockSpec>({
      .id = "def.invulnerable",
      .axis = "def",
      .tier = 3,
      .category = Category::effect,
      .status = BlockStatus::done,
      .summary = "Prevents all incoming damage (including Override and executes) while the unit remains free to move and fight.",
      .note = "Counterplay: crowd control, slows, silences, roots and knockbacks still apply normally during invulnerability, "
              "letting enemies lock down or disengage until the window ends.",
      .helpful = true,
      .params = {{"seconds", seconds(0.25, 5, "Duration.", 1.5)}},
      .slots = {},
      .resolve =
          [=](base::Ref<Rt> rt, base::Ref<CNode> n, base::Ref<FxCtx> c, base::Ref<Exec> x) {
            const auto t = liveUnit(rt, c->targetId);
            if (!t || !controllable(*t)) return;
            addStatus(rt, x, n, *t, StatusKind::invulnerable,
                      base::make<StatusOptions>({.value = 1, .ticks = ticksOf(rt, n->p["seconds"].asNumber())}));
          },
      .value =
          [=](base::Ref<Pricer> pr, base::Ref<CNode> n, base::Ref<PriceEnv> env) {
            const double secs = n->p["seconds"].asNumber();
            pr->addUptime(PricerAddUptimeBucket::immune, secs, env);
            // Scales with both durability and offensive output: an invulnerable carry keeps attacking freely.
            const double offenceScale = 1 + (pr->stats->weaponPower * pr->stats->fireRate) / (50 * 2);
            return (pr->k("invulnerableBase") + pr->k("invulnerablePerSecond") * secs) * armourFactor(pr) * base::min(2.5, offenceScale * 0.5 + 0.5);
          },
  });
  return value;
}

}  // namespace cl::sim
