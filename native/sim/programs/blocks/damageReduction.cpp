// Damage reduction (def.damage_reduction): reduces incoming Kinetic and Tech damage by a percentage and/or flat amount.
#include "sim/programs/blocks/damageReduction.h"
#include "sim/programs/api.h"
#include "sim/programs/blocks/common.h"
#include "sim/programs/status.h"
#include "sim/programs/types.h"

namespace cl::sim {

base::Ref<BlockSpec> defDamageReduction() {
  static thread_local const base::Ref<BlockSpec> value = base::make<BlockSpec>({
      .id = "def.damage_reduction",
      .axis = "def",
      .tier = 2,
      .category = Category::effect,
      .status = BlockStatus::done,
      .summary = "Reduces incoming Kinetic and Tech damage by a share and/or a flat amount per hit for a duration.",
      .note = "Applied after Plating and Firewall and before shields; multiple percentage reductions take the strongest, flat reductions add up. "
              "Timed window only, bounded by the runtime damage-reduction uptime ceiling (45% of any 12 s window). Counterplay: Override (true) "
              "damage bypasses damage reduction completely; wait out the duration or switch targets.",
      .helpful = true,
      .params =
          {
              {"pct", base::make<ParamSpecNumber>({.kind = ParamSpecTag::number,
                                                   .min = 0,
                                                   .max = 0.75,
                                                   .def = 0.3,
                                                   .unit = "share",
                                                   .doc = "Share of incoming Kinetic and Tech damage removed (0.3 = 30 % less)."})},
              {"flat", base::make<ParamSpecNumber>({.kind = ParamSpecTag::number,
                                                    .min = 0,
                                                    .max = 150,
                                                    .def = 0,
                                                    .unit = "damage",
                                                    .doc = "Flat Kinetic and Tech damage shaved off each hit."})},
              {"seconds", seconds(0.5, 15, "Duration.", 3)},
          },
      .slots = {},
      .check =
          [](base::Ref<CNode> n, base::Array<base::Ref<CNode>> /*nodes*/, base::Fn<void(std::string)> err) {
            if (n->p["pct"].asNumber() <= 0 && n->p["flat"].asNumber() <= 0) err(R"(give a positive "pct" or "flat" reduction)");
          },
      .resolve =
          [](base::Ref<Rt> rt, base::Ref<CNode> n, base::Ref<FxCtx> c, base::Ref<Exec> x) {
            const auto t = liveUnit(rt, c->targetId);
            if (!t || !controllable(*t)) return;
            const double ticks = holdTicks(rt, c, n->p["seconds"].asNumber());
            const double pct = n->p["pct"].asNumber();
            const double flat = n->p["flat"].asNumber();
            if (pct > 0) {
              addStatus(rt, x, n, *t, StatusKind::damage_reduction,
                        base::make<StatusOptions>({
                            .value = pct,
                            .ticks = ticks,
                            .stat = "pct",
                            .key = base::cat(x->seat, ":", x->prog->id, ":", n->idx, ":dmgred_pct"),
                        }));
            }
            if (flat > 0) {
              addStatus(rt, x, n, *t, StatusKind::damage_reduction,
                        base::make<StatusOptions>({
                            .value = flat,
                            .ticks = ticks,
                            .stat = "flat",
                            .key = base::cat(x->seat, ":", x->prog->id, ":", n->idx, ":dmgred_flat"),
                        }));
            }
          },
      .value =
          [](base::Ref<Pricer> pr, base::Ref<CNode> n, base::Ref<PriceEnv> env) {
            const double pct = n->p["pct"].asNumber();
            const double flat = n->p["flat"].asNumber();
            const double secs = n->p["seconds"].asNumber();
            // Two-point hit spectrum (typical 65-dmg attacks/pokes + 450-dmg heavy spells) with the 15% damage floor:
            // strictly monotonic in both pct and flat while pricing combined flat+pct EHP gain accurately.
            const double passSmall = base::max(0.15, base::max(0, 1 - flat / 65) * (1 - pct));
            const double passHeavy = base::max(0.15, base::max(0, 1 - flat / 450) * (1 - pct));
            const double effPass = 0.6 * passSmall + 0.4 * passHeavy;
            const double ehpGain = (1 / effPass - 1) * pr->stats->integrity * armourFactor(pr) * pr->k("ehpUsesPerMinute");
            const double hitsPerMin =
                pr->k("incomingAttacksPerMinute") + pr->k("incomingProgramsPerMinute") + pr->k("incomingWaveHitsPerMinute") * 0.4;
            const double flatPerMin = flat * hitsPerMin * pr->k("dmgReductionFlatFactor") * 0.5;
            const double totalPerMin = (ehpGain + flatPerMin) * pr->k("dmgReductionShare");
            if (pr->holding) return totalPerMin;
            const double up = buffUptime(pr, secs, env);
            const double perUse = pr->sustained ? 1 : base::max(1e-9, pr->g);
            const double effW = base::max(1e-9, env->w > 0 ? env->w : env->fire);
            return (totalPerMin * up * base::max(1, effW) * env->units) / (perUse * effW);
          },
      .sustainable = false,
  });
  return value;
}

}  // namespace cl::sim
