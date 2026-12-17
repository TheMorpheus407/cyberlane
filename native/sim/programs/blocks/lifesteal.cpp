// Life drain (def.lifesteal): heals the unit for a share of post-mitigation Integrity damage it deals from the
// chosen damage sources (basic attacks, Programs, Daemons, damage over time). Works as an always-on standing
// passive, a toggle, or a timed buff.
#include "sim/programs/blocks/lifesteal.h"

#include "sim/programs/api.h"
#include "sim/programs/blocks/common.h"
#include "sim/programs/status.h"
#include "sim/programs/types.h"

namespace cl::sim {

static base::Array<std::string> LIFESTEAL_SOURCES();

static base::Array<std::string> LIFESTEAL_SOURCES() {
  static thread_local const base::Array<std::string> value = {"basicAttack", "program", "daemon", "dot"};
  return value;
}

base::Ref<BlockSpec> defLifesteal() {
  static thread_local const base::Ref<BlockSpec> value = base::make<BlockSpec>({
      .id = "def.lifesteal",
      .axis = "def",
      .tier = 2,
      .category = Category::effect,
      .status = BlockStatus::done,
      .summary = "Restores Integrity equal to a share of post-mitigation damage the unit deals from the named sources.",
      .note = "Applies to Integrity damage dealt to Operatives, Drones and neutrals (not structures). Multiple lifesteal effects add up, "
              "capped at 80%. May stand in act.passive standing, act.toggle while, or as a timed buff.",
      .helpful = true,
      .params =
          {
              {"pct", base::make<ParamSpecNumber>({.kind = ParamSpecTag::number,
                                                   .min = 0.02,
                                                   .max = 0.5,
                                                   .def = 0.1,
                                                   .unit = "share",
                                                   .doc = "Share of dealt damage restored as Integrity (0.1 = 10%)."})},
              {"sources", base::make<ParamSpecSet>({.kind = ParamSpecTag::set,
                                                    .values = LIFESTEAL_SOURCES(),
                                                    .def = base::Array<std::string>{"basicAttack"},
                                                    .doc = "Damage sources that restore Integrity."})},
              {"seconds", seconds(0.5, 60, "Duration when applied outside a standing passive or toggle.", 5)},
          },
      .slots = {},
      .resolve =
          [=](base::Ref<Rt> rt, base::Ref<CNode> n, base::Ref<FxCtx> c, base::Ref<Exec> x) {
            const auto t = liveUnit(rt, c->targetId);
            if (!t || !controllable(*t)) return;
            const std::string src = base::fromJson<base::Array<std::string>>(n->p["sources"]).join(",");
            addStatus(rt, x, n, *t, StatusKind::lifesteal,
                      base::make<StatusOptions>({
                          .value = n->p["pct"].asNumber(),
                          .ticks = holdTicks(rt, c, n->p["seconds"].asNumber()),
                          .stat = src,
                      }));
          },
      .value = [=](base::Ref<Pricer> pr, base::Ref<CNode> n, base::Ref<PriceEnv> env) -> double {
        const double pct = n->p["pct"].asNumber();
        const auto sources = base::fromJson<base::Array<std::string>>(n->p["sources"]);
        const double secs = n->p["seconds"].asNumber();
        // Standing passives and toggles are up across the match; timed buffs count for the share of a minute they cover.
        const double uptime = pr->holding     ? 1
                              : pr->sustained ? base::min(1, secs / 60)
                                              : base::min(1, (appliedSeconds(pr, secs, env) * pr->uses) / 60);
        // Program, Daemon and DoT lifesteal is priced across the build once every Program's damage is known (price.ts).
        if (sources.some([&](std::string s) { return s != "basicAttack"; })) {
          pr->lifesteal(n, pct, sources, uptime * (pr->holding ? env->w : base::min(1, env->w)));
        }
        if (sources.indexOf("basicAttack") < 0) return 0;
        const double base_ = pr->rules->mitigationBase;
        const double critMul = 1 + (base::min(100, base::max(0, pr->stats->critChance)) / 100) * base::max(0, pr->rules->critMultiplier - 1);
        const double kPen = base::min(0.6, base::max(0, pr->stats->kineticPen / 100));
        const double perMinute = pr->stats->weaponPower * pr->stats->fireRate * critMul * 60;
        const double opDmg = (perMinute * pr->k("attackOnOperatives") * base_) / (base_ + pr->k("refTargetPlating") * (1 - kPen));
        const double droneDmg = perMinute * pr->k("attackOnDrones") * pr->rules->lifesteal->droneFactor * pr->k("lifestealDroneShare");
        const double healPerMinute = pct * (opDmg + droneDmg) * pr->k("healValue") * pr->k("lifestealCombatFactor") * armourFactor(pr);
        if (pr->sustained) return healPerMinute * uptime;
        // Inside a cast or trigger, value() returns value per use (multiplied by pr.g in price.ts).
        const double perUse = base::max(1e-9, pr->g);
        return (healPerMinute * uptime) / perUse;
      },
      .sustainable = true,
  });
  return value;
}

}  // namespace cl::sim
