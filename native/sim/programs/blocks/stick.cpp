// Sticky hit rule (hit.stick): attaches a travelling shot's `onEnd` payload to the first unit hit until `delay`
// seconds pass, then detonates at that unit's live position.
// Counterplay: visible timer icon on the stuck unit; `def.cleanse` with scope `all` strips the charge early;
// stasis or shields absorb the detonation; allies spread away before the fuse ends.
#include "sim/programs/blocks/stick.h"
#include "sim/programs/api.h"
#include "sim/programs/blocks/common.h"
#include "sim/programs/runtimeTypes.h"
#include "sim/programs/types.h"
#include "sim/types.h"

namespace cl::sim {

base::Ref<BlockSpec> hitStick() {
  static thread_local const base::Ref<BlockSpec> value = base::make<BlockSpec>({
      .id = "hit.stick",
      .axis = "hit",
      .tier = 2,
      .category = Category::hit,
      .status = BlockStatus::done,
      .summary = "Sticks to the first unit hit and detonates the line's `onEnd` at that unit's live position after `delay` seconds.",
      .note = "Counterplay: visible status timer on the carrier; `def.cleanse` (scope `all`) removes it before detonation, "
              "stasis or shields block the blast, and allies can move away during the fuse.",
      .params =
          {
              {"delay", seconds(0.5, 5, "Fuse time before `onEnd` detonates at the stuck unit's position.", 2)},
          },
      .slots = {},
      .value = [=](base::Ref<Pricer> pr, base::Ref<CNode> n, base::Ref<PriceEnv> /*env*/) { return blockable(pr, n) ? pr->k("blockedByDrones") : 1; },
      .pulse =
          [=](base::Ref<Rt> rt, base::Ref<CNode> /*n*/, base::Ref<Status> s, base::Ref<Entity> t) {
            const auto line = s->exec->prog->nodes.get(s->value);
            if (!line) return;
            const base::Ref<FxCtx> c = base::make<FxCtx>({
                .targetId = 0,
                .x = t->x,
                .y = t->y,
                .sx = t->x,
                .sy = t->y,
                .ax = t->x,
                .ay = t->y,
                .dx = 1,
                .dy = 0,
                .aimId = 0,
                .dist = s->dist,
                .stacks = s->stacks,
                .mul = s->mul,
                .self = false,
                .hold = false,
            });
            run(rt, s->exec, *line, "onEnd", c);
          },
  });
  return value;
}

}  // namespace cl::sim
