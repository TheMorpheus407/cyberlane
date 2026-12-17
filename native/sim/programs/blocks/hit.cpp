// Hit rules of a travelling shot (hit.*): what happens when it touches a unit. The resolver of a hit rule is the
// shot itself (programs/objects.ts reads the rule's numbers when the shot is launched); the price contribution
// is the number of units of value one shot is expected to reach.
#include "sim/programs/blocks/hit.h"
#include "sim/programs/blocks/common.h"

namespace cl::sim {

base::Ref<BlockSpec> hitFirst() {
  static thread_local const base::Ref<BlockSpec> value = base::make<BlockSpec>({
      .id = "hit.first",
      .axis = "hit",
      .tier = 1,
      .category = Category::hit,
      .status = BlockStatus::done,
      .summary = "The shot stops at the first unit it affects. The default if a line has no hit rule.",
      .note = "Which classes stop it is the line's `affects`: a line that affects only Operatives flies through Drones (hit.first_of_class in the "
              "survey) and costs more for it.",
      .params = {},
      .slots = {},
      .value = [=](base::Ref<Pricer> pr, base::Ref<CNode> n, base::Ref<PriceEnv> /*env*/) { return blockable(pr, n) ? pr->k("blockedByDrones") : 1; },
  });
  return value;
}

base::Ref<BlockSpec> hitPierce() {
  static thread_local const base::Ref<BlockSpec> value =
      base::make<BlockSpec>(
          {
              .id = "hit.pierce",
              .axis = "hit",
              .tier = 1,
              .category = Category::hit,
              .status = BlockStatus::done,
              .summary = "The shot hits up to `max` units along its path. Each unit already hit multiplies what the next one receives by `falloff`.",
              .params =
                  {
                      {"max", base::make<ParamSpecNumber>({.kind = ParamSpecTag::number,
                                                           .min = 2,
                                                           .max = 24,
                                                           .def = 5,
                                                           .integer = true,
                                                           .unit = "units",
                                                           .doc = "Units the shot can hit before it stops."})},
                      {"falloff", base::make<ParamSpecNumber>({.kind = ParamSpecTag::number,
                                                               .min = 0.1,
                                                               .max = 1,
                                                               .def = 1,
                                                               .unit = "",
                                                               .doc = "Multiplier per unit already hit (1 = no falloff)."})},
                  },
              .slots = {},
              .value =
                  [=](base::Ref<Pricer> pr, base::Ref<CNode> n, base::Ref<PriceEnv> /*env*/) {
                    // Nothing can body-block a piercing shot, and it reaches further units of value behind the first.
                    const double extra = extraTargets(pr, pr->k("pierceExtra") * (n->p["max"].asNumber() - 1));
                    return 1 + extra * n->p["falloff"].asNumber();
                  },
          });
  return value;
}

base::Ref<BlockSpec> hitReturn() {
  static thread_local const base::Ref<BlockSpec> value =
      base::make<BlockSpec>(
          {
              .id = "hit.return",
              .axis = "hit",
              .tier = 3,
              .category = Category::hit,
              .status = BlockStatus::done,
              .summary = "The shot pierces, turns around at the end of its range and flies back to its owner, hitting again on the way.",
              .note =
                  "The way back follows the owner. Reaching the owner is a catch (recharge source rch.catch). If the owner is dead the shot is lost.",
              .params =
                  {
                      {"max", base::make<ParamSpecNumber>({.kind = ParamSpecTag::number,
                                                           .min = 1,
                                                           .max = 24,
                                                           .def = 5,
                                                           .integer = true,
                                                           .unit = "units",
                                                           .doc = "Units the shot can hit on each leg."})},
                      {"factor", base::make<ParamSpecNumber>({.kind = ParamSpecTag::number,
                                                              .min = 0.1,
                                                              .max = 2,
                                                              .def = 1,
                                                              .unit = "",
                                                              .doc = "Multiplier for what units receive on the way back."})},
                  },
              .slots = {},
              .value =
                  [=](base::Ref<Pricer> pr, base::Ref<CNode> n, base::Ref<PriceEnv> /*env*/) {
                    const double extra = extraTargets(pr, pr->k("pierceExtra") * (n->p["max"].asNumber() - 1));
                    return (1 + extra) * (1 + n->p["factor"].asNumber() * pr->k("returnHitShare"));
                  },
          });
  return value;
}

}  // namespace cl::sim
