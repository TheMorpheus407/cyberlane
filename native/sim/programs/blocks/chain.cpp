// Chaining delivery (del.chain): hits the primary target and jumps up to `jumps` times to the nearest unhit unit
// within `jumpRange`, multiplying child amounts by `falloff` on each jump.
#include "sim/programs/blocks/chain.h"
#include "sim/programs/api.h"
#include "sim/programs/blocks/common.h"
#include "sim/programs/runtimeTypes.h"
#include "sim/programs/statusHooks.h"
#include "sim/programs/types.h"
#include "sim/systems/events.h"
#include "sim/types.h"
#include "sim/world/entity.h"

namespace cl::sim {

static double jumpSum(double jumps, double falloff, double cap);

/** Geometric sum of falloff^1 + ... + falloff^jumps, discounting jumps beyond `cap` to a quarter. */
static double jumpSum(double jumps, double falloff, double cap) {
  double sum = 0;
  double factor = 1;
  for (double i = 1; i <= jumps; i++) {
    factor *= falloff;
    sum += factor * (i <= cap ? 1 : 0.25);
  }
  return sum;
}

base::Ref<BlockSpec> delChain() {
  static thread_local const base::Ref<BlockSpec> value = base::make<BlockSpec>({
      .id = "del.chain",
      .axis = "del",
      .tier = 2,
      .category = Category::delivery,
      .status = BlockStatus::done,
      .summary = "Hits the primary target and jumps up to jumps times to nearby unhit units within jumpRange, multiplying child amounts by falloff "
                 "each jump.",
      .note = "Needs a starting unit (inside a trigger or another delivery). Each jump picks the nearest unhit accepted unit within jumpRange of the "
              "previous unit (ties by id), so one activation hits each unit at most once.",
      .params =
          {
              {"jumps", base::make<ParamSpecNumber>({.kind = ParamSpecTag::number,
                                                     .min = 1,
                                                     .max = 10,
                                                     .def = 3,
                                                     .integer = true,
                                                     .unit = "jumps",
                                                     .doc = "Maximum jumps after the primary target (total units hit is up to 1 + jumps)."})},
              {"jumpRange", metres(1, 14, "Maximum distance from the previous unit to the next jump target.", 5)},
              {"falloff", base::make<ParamSpecNumber>({.kind = ParamSpecTag::number,
                                                       .min = 0.1,
                                                       .max = 1,
                                                       .def = 1,
                                                       .unit = "",
                                                       .doc = "Multiplier applied to child amounts on each jump (1 = no falloff)."})},
              {"delay", seconds(0, 0.5, "Delay between consecutive jumps.", 0)},
              {"side", SIDE()},
              {"affects", AFFECTS()},
          },
      .slots = {{"effects", unitSlot("what happens to each unit hit by the chain", true)}},
      .check =
          [](base::Ref<CNode> n, base::Array<base::Ref<CNode>> /*nodes*/, base::Fn<void(std::string)> err) {
            if (!n->hasUnit) err("del.chain needs a starting unit; put it inside a delivery or a trigger");
          },
      .multiplicity = [](base::Ref<CNode> n, std::string, base::Array<base::Ref<CNode>>) { return 1 + (n->p["jumps"].asNumber()); },
      .resolve =
          [](base::Ref<Rt> rt, base::Ref<CNode> n, base::Ref<FxCtx> c, base::Ref<Exec> x) {
            const double jumps = n->p["jumps"].asNumber();
            const double jumpRange = n->p["jumpRange"].asNumber();
            const double falloff = n->p["falloff"].asNumber();
            const double stepDelay = ticksOf(rt, n->p["delay"].asNumber());
            const base::Set<double> visited{};
            const base::Array<base::Ref<Entity>> chain{};
            const auto first = liveUnit(rt, c->targetId);
            double cx = c->x;
            double cy = c->y;
            if (first && accepts(x, n, *first)) {
              if (first->team != x->team && consumeSpellShield(rt, *first, x)) return;
              visited.add(first->id);
              chain.push(*first);
              cx = first->x;
              cy = first->y;
              run(rt, x, n, "effects", hitCtx(c, *first));
            } else if (c->targetId != 0) {
              visited.add(c->targetId);
            }
            double mulFactor = 1;
            for (double j = 1; j <= jumps; j++) {
              const auto near = unitsInCircle(rt, cx, cy, jumpRange);
              base::Opt<base::Ref<Entity>> best = base::none;
              double bestD2 = base::Infinity;
              for (double i = 0; i < near.length(); i++) {
                const auto u = near[i];
                if (visited.has(u->id) || !accepts(x, n, u)) continue;
                if (u->team != x->team && !seenByTeam(u, x->team)) continue;
                const double dx = u->x - cx;
                const double dy = u->y - cy;
                const double d2 = dx * dx + dy * dy;
                if (d2 < bestD2 || (d2 == bestD2 && best != base::none && u->id < best->id)) {
                  best = u;
                  bestD2 = d2;
                }
              }
              if (!best) break;
              if (best->team != x->team && consumeSpellShield(rt, *best, x)) break;
              visited.add(best->id);
              chain.push(*best);
              mulFactor *= falloff;
              const auto k = hitCtx(c, *best);
              k->sx = cx;
              k->sy = cy;
              k->mul *= mulFactor;
              cx = best->x;
              cy = best->y;
              run(rt, x, n, "effects", k, stepDelay * j);
            }
            if (chain.length() > 0) emitAttackArc(rt->world, ownerOf(rt, x), chain, x->prog->id);
          },
      .price =
          [](base::Ref<Pricer> pr, base::Ref<CNode> n, base::Ref<PriceEnv> env) {
            const double jumps = n->p["jumps"].asNumber();
            const double jumpRange = n->p["jumpRange"].asNumber();
            const double falloff = n->p["falloff"].asNumber();
            const double delayMul = 1 / (1 + pr->k("delayDiscount") * (n->p["delay"].asNumber()) * base::min(jumps, 3));
            const bool ally = n->p["side"].asString() == "ally";
            const double found = (jumpRange / (jumpRange + pr->k("chainRangeRef"))) * delayMul;
            // Primary target plus extra Operative jumps: team fights jump across enemy Operatives; duels can bounce from a
            // Drone wave onto the lane opponent.
            const double opExtraRaw = ally           ? base::min(jumps, base::max(0, pr->foes - 1))
                                      : pr->foes > 1 ? base::min(jumps, pr->foes - 1)
                                                     : base::min(1, pr->k("chainAdjacentOp") * jumps);
            const double opExtraHits = opExtraRaw * found;
            const double opCap = base::max(0, pr->foes - 1);
            const double opExtraWeighted = (ally || pr->foes > 1 ? jumpSum(base::min(jumps, opCap), falloff, opCap)
                                                                 : base::min(1, pr->k("chainAdjacentOp") * jumpSum(jumps, falloff, 3))) *
                                           found;
            const double opAffect = ally ? 1 : affectsFactor(pr, n);
            const double opHits = opAffect * (1 + opExtraHits);
            const double effMul = opHits > 0 ? (1 + opExtraWeighted) / (1 + opExtraHits) : 1;
            // On waves, the chain hits the primary Drone plus up to `jumps` nearby Drones at falloff without areaDroneHits sharing.
            const double waveSpam = !pr->sustained && !pr->chargedTrigger ? 1 + base::max(0, pr->uses - 7) * 0.08 : 1;
            const double laneCadence = !pr->sustained && !pr->chargedTrigger && pr->g1 > 0 ? base::max(1, (pr->uses * 0.56) / pr->g1) * waveSpam : 1;
            const double waveWeighted = touchesWaves(n) ? (1 + jumpSum(jumps, falloff, pr->k("maxDrones") - 1) * found) * 2.0 * laneCadence : 0;
            const double baseW = env->w > 0 ? env->w : env->fire;
            const double baseWFull = env->wFull > 0 ? env->wFull : env->fire;
            const double baseN = env->n > 0 ? env->n : env->fire;
            const auto next = base::make<PriceEnv>({
                .w = baseW * opHits,
                .wFull = baseWFull * opHits,
                .rel = env->rel,
                .gate = env->gate,
                .self = false,
                .every = env->every,
                .cast = env->cast,
                .n = baseN * opHits,
                .units = env->units * base::max(1, opHits),
                .pve = effMul > 0 ? (env->pve * waveWeighted) / effMul : 0,
                .siege = touchesStructures(n) ? env->siege / base::max(1e-6, effMul) : 0,
                .fire = env->fire,
                .condScale = env->condScale,
                .condKeys = env->condKeys,
                .maxRange = env->maxRange,
            });
            const double prevMul = pr->mul;
            pr->mul = prevMul * effMul;
            const double total = pr->slot(n, "effects", next);
            pr->mul = prevMul;
            return total;
          },
  });
  return value;
}

}  // namespace cl::sim
