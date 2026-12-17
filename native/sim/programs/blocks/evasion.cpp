// Basic-attack evasion/block (def.evasion): causes incoming basic attacks to miss for a duration or hit count.
#include "sim/programs/blocks/evasion.h"

#include "sim/programs/api.h"
#include "sim/programs/blocks/common.h"
#include "sim/programs/status.h"
#include "sim/programs/types.h"

namespace cl::sim {

base::Ref<BlockSpec> defEvasion() {
  static thread_local const base::Ref<BlockSpec> value = base::make<BlockSpec>({
      .id = "def.evasion",
      .axis = "def",
      .tier = 2,
      .category = Category::effect,
      .status = BlockStatus::done,
      .summary = "Causes incoming enemy basic attacks to miss, dealing no damage and triggering no on-hit Daemons.",
      .note = "With `hits` = 0, evades all basic attacks for the full duration; with `hits` > 0, blocks up to that many basic attacks before "
              "ending. Counterplay: Programs and area effects ignore evasion completely; finite hit-count blocks can be stripped quickly by "
              "Drones or rapid fire.",
      .helpful = true,
      .params =
          {
              {"seconds", seconds(0.5, 10, "Duration.", 2.5)},
              {"hits", base::make<ParamSpecNumber>({
                           .kind = ParamSpecTag::number,
                           .min = 0,
                           .max = 10,
                           .def = 0,
                           .integer = true,
                           .unit = "",
                           .doc = "0 = evade all attacks during the window; above 0 = maximum attacks blocked.",
                       })},
          },
      .slots = {},
      .resolve =
          [=](base::Ref<Rt> rt, base::Ref<CNode> n, base::Ref<FxCtx> c, base::Ref<Exec> x) {
            const auto t = liveUnit(rt, c->targetId);
            if (!t || !controllable(*t)) return;
            addStatus(rt, x, n, *t, StatusKind::evasion,
                      base::make<StatusOptions>({
                          .value = n->p["hits"].asNumber(),
                          .ticks = holdTicks(rt, c, n->p["seconds"].asNumber()),
                      }));
          },
      .value =
          [=](base::Ref<Pricer> pr, base::Ref<CNode> n, base::Ref<PriceEnv> env) {
            const double secs = appliedSeconds(pr, n->p["seconds"].asNumber(), env);
            const double hits = n->p["hits"].asNumber();
            const double rate = base::max(0.5, pr->k("evasionHitsPerSecond"));
            const double effSecs = hits > 0 ? (secs * hits) / (hits + secs * rate * 0.5) : secs;
            const double mult = pr->sustained ? pr->k("fightsPerMinute") : 1;
            return pr->k("evasionPerSecond") * effSecs * mult * armourFactor(pr);
          },
      .sustainable = true,
  });
  return value;
}

}  // namespace cl::sim
