// Health floor (def.health_floor): prevents Integrity from falling below a minimum share while active.
#include "sim/programs/blocks/healthFloor.h"
#include "sim/programs/api.h"
#include "sim/programs/blocks/common.h"
#include "sim/programs/status.h"
#include "sim/programs/types.h"

namespace cl::sim {

base::Ref<BlockSpec> defHealthFloor() {
  static thread_local const base::Ref<BlockSpec> value = base::make<BlockSpec>({
      .id = "def.health_floor",
      .axis = "def",
      .tier = 3,
      .category = Category::effect,
      .status = BlockStatus::done,
      .summary = "Prevents the unit's Integrity from dropping below a minimum share (at least 1 Integrity), even against executes.",
      .note = "Counterplay: the target still takes damage down to the floor and remains fully vulnerable to all crowd control; "
              "kite, stun or apply damage over time to finish it the instant the floor expires.",
      .helpful = true,
      .params =
          {
              {"minPct", base::make<ParamSpecNumber>({.kind = ParamSpecTag::number,
                                                      .min = 0.01,
                                                      .max = 0.35,
                                                      .def = 0.05,
                                                      .unit = "share",
                                                      .doc = "Minimum share of maximum Integrity preserved while active."})},
              {"seconds", seconds(1, 8, "Duration.", 3)},
          },
      .slots = {},
      .resolve =
          [](base::Ref<Rt> rt, base::Ref<CNode> n, base::Ref<FxCtx> c, base::Ref<Exec> x) {
            const auto t = liveUnit(rt, c->targetId);
            if (!t || !controllable(*t)) return;
            addStatus(rt, x, n, *t, StatusKind::health_floor,
                      base::make<StatusOptions>({.value = n->p["minPct"].asNumber(), .ticks = ticksOf(rt, n->p["seconds"].asNumber())}));
          },
      .value =
          [](base::Ref<Pricer> pr, base::Ref<CNode> n, base::Ref<PriceEnv> env) {
            const double secs = n->p["seconds"].asNumber();
            const double minPct = n->p["minPct"].asNumber();
            pr->addUptime(PricerAddUptimeBucket::immune, secs * 0.95, env);
            const double offenceScale = 1 + (pr->stats->weaponPower * pr->stats->fireRate) / 120;
            return (pr->k("healthFloorBase") + pr->k("healthFloorPerSecond") * secs * (1 + minPct * 1.5)) * armourFactor(pr) *
                   base::min(2.2, offenceScale * 0.5 + 0.5);
          },
  });
  return value;
}

}  // namespace cl::sim
