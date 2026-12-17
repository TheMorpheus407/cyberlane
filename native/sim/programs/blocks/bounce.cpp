// Ricochet hit rule (hit.bounce): redirects a travelling shot to the nearest unhit unit within `bounceRange`.
// Counterplay: spread beyond `bounceRange`, duck behind a projectile barrier, or dodge the opening shot.
#include "sim/programs/blocks/bounce.h"
#include "sim/programs/blocks/common.h"

namespace cl::sim {

static double bounceWeight(double bounces, double falloff);

/** Weighted sum of falloff^1 + ... + falloff^bounces. */
static double bounceWeight(double bounces, double falloff) {
  double sum = 0;
  double f = 1;
  for (double i = 1; i <= bounces; i++) {
    f *= falloff;
    sum += f;
  }
  return sum;
}

base::Ref<BlockSpec> hitBounce() {
  static thread_local const base::Ref<BlockSpec> value =
      base::make<BlockSpec>(
          {
              .id = "hit.bounce",
              .axis = "hit",
              .tier = 2,
              .category = Category::hit,
              .status = BlockStatus::done,
              .summary =
                  "After hitting a unit, the shot ricochets toward the nearest unhit accepted unit within `bounceRange`, up to `bounces` times.",
              .note = "Counterplay: stand outside `bounceRange` of teammates or Drones when the shot lands, intercept with `def.projectile_block`, "
                      "or dodge the first shot. A bounce is launched at the unit it picked: it follows that unit, hits it alone and multiplies "
                      "effects by `falloff`.",
              .params =
                  {
                      {"bounces", base::make<ParamSpecNumber>({.kind = ParamSpecTag::number,
                                                               .min = 1,
                                                               .max = 6,
                                                               .def = 2,
                                                               .integer = true,
                                                               .unit = "bounces",
                                                               .doc = "Extra targets the shot can ricochet to after the first hit."})},
                      {"bounceRange", metres(2, 12, "Search radius from each hit unit to the next target.", 5)},
                      {"falloff", base::make<ParamSpecNumber>({.kind = ParamSpecTag::number,
                                                               .min = 0.3,
                                                               .max = 1,
                                                               .def = 0.85,
                                                               .unit = "",
                                                               .doc = "Multiplier applied to effects on each bounce."})},
                  },
              .slots = {},
              .value =
                  [=](base::Ref<Pricer> pr, base::Ref<CNode> n, base::Ref<PriceEnv> /*env*/) {
                    const double bounces = n->p["bounces"].asNumber();
                    const double range = n->p["bounceRange"].asNumber();
                    const double falloff = n->p["falloff"].asNumber();
                    const double first = blockable(pr, n) ? pr->k("blockedByDrones") : 1;
                    const double found = range / (range + pr->k("bounceRangeRef"));
                    // Even in 1v1 a ricochet can bounce off a Drone onto an adjacent Operative, so extra bounces keep positive value.
                    const double extra = extraTargets(pr, pr->k("bounceExtra") * bounceWeight(bounces, falloff)) +
                                         pr->k("bounceDuelBonus") * bounceWeight(bounces, falloff);
                    return first + extra * found;
                  },
          });
  return value;
}

}  // namespace cl::sim
