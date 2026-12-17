// Healing and shields (def.*), and the stat changes of st.* and vis.reveal. Reactive defences are priced as if
// they always came in time (spec v3 section 8): a script places them perfectly.
#include "sim/programs/blocks/def.h"
#include "sim/context.h"
#include "sim/programs/api.h"
#include "sim/programs/blocks/common.h"
#include "sim/programs/status.h"
#include "sim/programs/statusHooks.h"
#include "sim/programs/types.h"
#include "sim/systems/events.h"

namespace cl::sim {

static ParamSpec STAT();
static base::Record<double> STAT_CAP();

/** Seconds between two pulses of healing over time. */
constexpr double HOT_INTERVAL = 0.5;

base::Ref<BlockSpec> defHeal() {
  static thread_local const base::Ref<BlockSpec> value = base::make<BlockSpec>({
      .id = "def.heal",
      .axis = "def",
      .tier = 1,
      .category = Category::effect,
      .status = BlockStatus::done,
      .summary = "Restores Integrity, at once or spread over a duration.",
      .note = "Never above the maximum. Structures cannot be healed.",
      .helpful = true,
      .params =
          {
              {"amount", base::make<ParamSpecAmount>(
                             {.kind = ParamSpecTag::amount, .max = 3000, .doc = "Integrity restored in total (flat and scaling parts)."})},
              {"seconds", seconds(0, 20, "0 = at once; otherwise the amount is spread over this time in pulses of half a second.", 0)},
          },
      .slots = {},
      .check =
          [=](base::Ref<CNode> n, base::Array<base::Ref<CNode>> /*nodes*/, base::Fn<void(std::string)> err) {
            const double secs = n->p["seconds"].asNumber();
            if (secs > 0 && secs < HOT_INTERVAL) err(base::cat("\"seconds\" must be 0 (instant) or at least ", HOT_INTERVAL, " s"));
          },
      .resolve =
          [=](base::Ref<Rt> rt, base::Ref<CNode> n, base::Ref<FxCtx> c, base::Ref<Exec> x) {
            const auto t = liveUnit(rt, c->targetId);
            if (!t || !controllable(*t)) return;
            const double secs = n->p["seconds"].asNumber();
            if (secs > 0) {
              addStatus(rt, x, n, *t, StatusKind::hot,
                        base::make<StatusOptions>({
                            .value = 0,
                            .ticks = ticksOf(rt, secs),
                            .interval = ticksOf(rt, HOT_INTERVAL),
                            .c = c,
                        }));
              return;
            }
            const auto owner = ownerOf(rt, x);
            const double power = 1 + owner->healPower;
            const double amount = applyHealCut(*t, evalAmount(rt, x, c, base::fromJson<base::Ref<Amount>>(n->p["amount"]), 3000) * power);
            const double before = t->hp;
            t->hp = base::min(t->maxHp, t->hp + amount);
            emitHeal(rt->world, *t, t->hp - before, owner);
          },
      .value = [=](base::Ref<Pricer> pr, base::Ref<CNode> n, base::Ref<PriceEnv> /*env*/) -> double {
        // A heal does not wait for a fight: Integrity is lost all the time, and every point restored keeps its owner on
        // the lane. Stored charges beyond 1 still raise burst-heal value monotonically (r = g / g1 >= 1), and spreading
        // healing over time (`seconds > 0`) discounts slightly against instant healing.
        const double baseAll = pr->sustained || pr->g <= 0 ? 1 : base::max(1, (pr->uses * pr->k("healUseShare")) / pr->g);
        const double r = pr->sustained || pr->g1 <= 0 ? 1 : base::max(1, pr->g / pr->g1);
        const double all = baseAll * (1 + 0.6 * (r - 1));
        // Bounded HoT discount: out of combat a heal-over-time restores full Integrity, so longer durations never
        // collapse below 80% of instant heal value (closes run-11 h5-6 / h4-10 4–6.45 s HoT discount farming).
        const double overTime = 0.8 + 0.2 / (1 + 0.25 * (n->p["seconds"].asNumber()));
        const double power = 1 + base::max(0, pr->stats->healPower) / 100;
        return pr->k("healValue") * pr->amount(base::fromJson<base::Ref<Amount>>(n->p["amount"]), n) * power * all * overTime * armourFactor(pr);
      },
      .pulse =
          [=](base::Ref<Rt> rt, base::Ref<CNode> n, base::Ref<Status> s, base::Ref<Entity> t) {
            const auto c = base::make<FxCtx>({
                .targetId = t->id,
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
            const auto owner = ownerOf(rt, s->exec);
            const double total = evalAmount(rt, s->exec, c, base::fromJson<base::Ref<Amount>>(n->p["amount"]), 3000) * (1 + owner->healPower);
            const double perPulse = applyHealCut(t, (total * HOT_INTERVAL) / (n->p["seconds"].asNumber()));
            const double before = t->hp;
            t->hp = base::min(t->maxHp, t->hp + perPulse);
            emitHeal(rt->world, t, t->hp - before, owner);
          },
  });
  return value;
}

base::Ref<BlockSpec> defShield() {
  static thread_local const base::Ref<BlockSpec> value = base::make<BlockSpec>({
      .id = "def.shield",
      .axis = "def",
      .tier = 1,
      .category = Category::effect,
      .status = BlockStatus::done,
      .summary = "Temporary extra Integrity that takes damage first and expires.",
      .note = "Absorbs every damage type after Plating and Firewall. Shields from different blocks add up; the oldest is used first. A live shield "
              "reserves its Program's price (see transaction).",
      .helpful = true,
      .params =
          {
              {"amount", base::make<ParamSpecAmount>({.kind = ParamSpecTag::amount, .max = 3000, .doc = "Damage the shield absorbs."})},
              {"seconds", seconds(0.5, 20, "Duration.")},
          },
      .slots = {},
      .resolve =
          [=](base::Ref<Rt> rt, base::Ref<CNode> n, base::Ref<FxCtx> c, base::Ref<Exec> x) {
            const auto t = liveUnit(rt, c->targetId);
            if (!t || !controllable(*t)) return;
            const double power = 1 + ownerOf(rt, x)->healPower;
            addStatus(rt, x, n, *t, StatusKind::shield,
                      base::make<StatusOptions>({
                          .value = evalAmount(rt, x, c, base::fromJson<base::Ref<Amount>>(n->p["amount"]), 3000) * power,
                          .ticks = ticksOf(rt, n->p["seconds"].asNumber()),
                      }));
          },
      .value = [=](base::Ref<Pricer> pr, base::Ref<CNode> n, base::Ref<PriceEnv> /*env*/) -> double {
        // A short shield has to be timed; above 3 s extra duration still carries smooth diminishing value without clamping.
        const double secs = n->p["seconds"].asNumber();
        const double lasting =
            pr->k("shieldBase") + base::min(3, secs) * pr->k("shieldPerSecond") + (secs > 3 ? (0.18 * (secs - 3)) / (secs + 3) : 0);
        // Like a heal, a shield does not wait for a fight: Integrity is lost on the lane all the time (to Drones and
        // structures as much as to Operatives), and a script puts every charge in front of damage that is coming. So
        // the uses that count are a share of all uses per minute (`shieldUseShare`), where that is more than the
        // uses g(U) keeps for fights. At 0 the term is off and a shield is priced for its uses in fights alone.
        const double all = pr->sustained || pr->g <= 0 ? 1 : base::max(1, (pr->uses * pr->k("shieldUseShare")) / pr->g);
        // Shields take damage after Plating and Firewall, so they too are worth more on an armoured build.
        const double power = 1 + base::max(0, pr->stats->healPower) / 100;
        return pr->k("shieldValue") * pr->amount(base::fromJson<base::Ref<Amount>>(n->p["amount"]), n) * power * lasting * all * armourFactor(pr);
      },
  });
  return value;
}

static ParamSpec STAT() {
  static thread_local const ParamSpec value = base::make<ParamSpecEnum>({
      .kind = ParamSpecTag::enum_,
      .values = BUFF_STATS(),
      .doc = "The stat that changes.",
  });
  return value;
}

/** Largest sensible change per stat, so that a typo cannot buy a thousand attacks per second. */
static base::Record<double> STAT_CAP() {
  static thread_local const base::Record<double> value = {
      {"weaponPower", 1000}, {"plating", 500}, {"firewall", 500}, {"fireRate", 3}, {"regen", 100},
  };
  return value;
}

base::Ref<BlockSpec> stBuff() {
  static thread_local const base::Ref<BlockSpec> value = base::make<BlockSpec>({
      .id = "st.buff",
      .axis = "st",
      .tier = 1,
      .category = Category::effect,
      .status = BlockStatus::done,
      .summary = "Raises a stat of the unit for a duration: Weapon Power, Plating, Firewall, Fire Rate or regeneration.",
      .note = "Buffs from different blocks add up. In the always-on part of a passive or a toggle the buff has no end and is priced exactly like the "
              "Augment for the same stat. With `perStack` inside stk.stack, scales by the current stack count.",
      .helpful = true,
      .params =
          {
              {"stat", STAT()},
              {"amount",
               base::make<ParamSpecNumber>({.kind = ParamSpecTag::number,
                                            .min = 0,
                                            .max = 1000,
                                            .def = 0,
                                            .unit = "points",
                                            .doc = "Base amount added (Fire Rate in attacks per second, regeneration in Integrity per second)."})},
              {"perStack", base::make<ParamSpecNumber>({.kind = ParamSpecTag::number,
                                                        .min = 0.01,
                                                        .max = 500,
                                                        .optional = true,
                                                        .unit = "points per stack",
                                                        .doc = "Extra amount added per stack handed over by stk.stack."})},
              {"seconds", seconds(0.5, 60, "Duration.", 5)},
          },
      .slots = {},
      .check =
          [=](base::Ref<CNode> n, base::Array<base::Ref<CNode>> /*nodes*/, base::Fn<void(std::string)> err) {
            const std::string stat = n->p["stat"].asString();
            const double cap = STAT_CAP().get(stat).orElse(base::NaN);
            const double amount = n->p["amount"].asNumber();
            const double perStack = base::fromJson<base::Opt<double>>(n->p.get("perStack").orElse(base::none)).orElse(0);
            if (amount <= 0 && perStack <= 0) err("give \"amount\" or \"perStack\"");
            if (amount > cap) err(base::cat("\"amount\" for ", stat, " may be at most ", cap));
            if (perStack > cap) err(base::cat("\"perStack\" for ", stat, " may be at most ", cap));
          },
      .resolve =
          [=](base::Ref<Rt> rt, base::Ref<CNode> n, base::Ref<FxCtx> c, base::Ref<Exec> x) {
            const auto t = liveUnit(rt, c->targetId);
            if (!t || !controllable(*t)) return;
            const std::string stat = n->p["stat"].asString();
            const double total = base::min(
                STAT_CAP().get(stat).orElse(base::NaN),
                (n->p["amount"].asNumber()) + (base::fromJson<base::Opt<double>>(n->p.get("perStack").orElse(base::none)).orElse(0)) * c->stacks);
            if (total <= 0) return;
            const double perTick = stat == "regen" ? rt->ctx->rules->tickRate : 1;
            addStatus(rt, x, n, *t, StatusKind::buff,
                      base::make<StatusOptions>({
                          .value = total / perTick,
                          .ticks = holdTicks(rt, c, n->p["seconds"].asNumber()),
                          .stat = stat,
                      }));
          },
      .value = [=](base::Ref<Pricer> pr, base::Ref<CNode> n, base::Ref<PriceEnv> env) -> double {
        const std::string stat = n->p["stat"].asString();
        const double amount = base::min(
            STAT_CAP().get(stat).orElse(base::NaN),
            (n->p["amount"].asNumber()) + (base::fromJson<base::Opt<double>>(n->p.get("perStack").orElse(base::none)).orElse(0)) * pr->stacks);
        if (amount <= 0) return 0;
        if (pr->holding) {
          // Priced with the Augments: the standing stats of the build include it.
          pr->standing(stat, amount);
          return 0;
        }
        const double secs = n->p["seconds"].asNumber();
        const double up = buffUptime(pr, secs, env);
        pr->timedBuff(stat, amount, up);
        const double perUse = pr->sustained ? 1 : base::max(1e-9, pr->g);
        const double effW = base::max(1e-9, env->w > 0 ? env->w : env->fire);
        const double fightVal = pr->timedStatValue(stat, amount, up, PricerTimedStatValuePart::fight) * up * base::max(1, effW) * env->units;
        const double siegeVal = pr->timedStatValue(stat, amount, up, PricerTimedStatValuePart::siege) * up;
        return (fightVal + siegeVal) / (perUse * effW);
      },
      .sustainable = true,
  });
  return value;
}

base::Ref<BlockSpec> stDebuff() {
  static thread_local const base::Ref<BlockSpec> value = base::make<BlockSpec>({
      .id = "st.debuff",
      .axis = "st",
      .tier = 1,
      .category = Category::effect,
      .status = BlockStatus::done,
      .summary = "Lowers a stat of the unit for a duration (a Fire Rate debuff is the survey's fire-rate slow).",
      .note = "Plating and Firewall can be pushed below zero only as far as zero counts: mitigation never turns into extra damage. With `perStack` "
              "inside stk.stack, scales by the current stack count.",
      .hostile = true,
      .params =
          {
              {"stat", STAT()},
              {"amount", base::make<ParamSpecNumber>(
                             {.kind = ParamSpecTag::number, .min = 0, .max = 1000, .def = 0, .unit = "points", .doc = "Base amount taken away."})},
              {"perStack", base::make<ParamSpecNumber>({.kind = ParamSpecTag::number,
                                                        .min = 0.01,
                                                        .max = 500,
                                                        .optional = true,
                                                        .unit = "points per stack",
                                                        .doc = "Extra amount taken away per stack handed over by stk.stack."})},
              {"seconds", seconds(0.5, 30, "Duration.", 4)},
          },
      .slots = {},
      .check =
          [=](base::Ref<CNode> n, base::Array<base::Ref<CNode>> /*nodes*/, base::Fn<void(std::string)> err) {
            const std::string stat = n->p["stat"].asString();
            const double cap = STAT_CAP().get(stat).orElse(base::NaN);
            const double amount = n->p["amount"].asNumber();
            const double perStack = base::fromJson<base::Opt<double>>(n->p.get("perStack").orElse(base::none)).orElse(0);
            if (amount <= 0 && perStack <= 0 && (!n->scales || !n->scales->has("amount"))) err("give \"amount\" or \"perStack\"");
            if (amount > cap) err(base::cat("\"amount\" for ", stat, " may be at most ", cap));
            if (perStack > cap) err(base::cat("\"perStack\" for ", stat, " may be at most ", cap));
          },
      .resolve =
          [=](base::Ref<Rt> rt, base::Ref<CNode> n, base::Ref<FxCtx> c, base::Ref<Exec> x) {
            const auto t = liveUnit(rt, c->targetId);
            if (!t || !controllable(*t)) return;
            const std::string stat = n->p["stat"].asString();
            const double total = base::min(
                STAT_CAP().get(stat).orElse(base::NaN),
                (n->p["amount"].asNumber()) + (base::fromJson<base::Opt<double>>(n->p.get("perStack").orElse(base::none)).orElse(0)) * c->stacks);
            if (total <= 0) return;
            const double perTick = stat == "regen" ? rt->ctx->rules->tickRate : 1;
            addStatus(rt, x, n, *t, StatusKind::debuff,
                      base::make<StatusOptions>({
                          .value = total / perTick,
                          .ticks = holdTicks(rt, c, n->p["seconds"].asNumber()),
                          .stat = stat,
                      }));
          },
      .value = [=](base::Ref<Pricer> pr, base::Ref<CNode> n, base::Ref<PriceEnv> env) -> double {
        const std::string stat = n->p["stat"].asString();
        const double amount = base::min(
            STAT_CAP().get(stat).orElse(base::NaN),
            (n->p["amount"].asNumber()) + (base::fromJson<base::Opt<double>>(n->p.get("perStack").orElse(base::none)).orElse(0)) * pr->stacks);
        if (amount <= 0) return 0;
        if (pr->holding && env->self) {
          // A lasting debuff on oneself is a stat given up: it lowers the standing stats.
          pr->standing(stat, -amount);
          return 0;
        }
        return pr->k(base::cat("debuff.", stat)) * amount * appliedSeconds(pr, n->p["seconds"].asNumber(), env);
      },
      .sustainable = true,
  });
  return value;
}

base::Ref<BlockSpec> stVulnerable() {
  static thread_local const base::Ref<BlockSpec> value = base::make<BlockSpec>({
      .id = "st.vulnerable",
      .axis = "st",
      .tier = 2,
      .category = Category::effect,
      .status = BlockStatus::done,
      .summary = "The unit takes more damage of every type for a duration.",
      .note = "Applied after Plating and Firewall and before shields. Several of these do not add up: the strongest applies. Structures are immune. "
              "Inside del.self it is a chosen drawback: more damage taken for a while after the use.",
      .hostile = true,
      .params =
          {
              {"pct", base::make<ParamSpecNumber>({.kind = ParamSpecTag::number,
                                                   .min = 0.05,
                                                   .max = 1,
                                                   .unit = "share",
                                                   .doc = "Share of extra damage taken (0.25 = a quarter more)."})},
              {"seconds", seconds(0.5, 20, "Duration.", 4)},
          },
      .slots = {},
      .resolve =
          [=](base::Ref<Rt> rt, base::Ref<CNode> n, base::Ref<FxCtx> c, base::Ref<Exec> x) {
            const auto t = liveUnit(rt, c->targetId);
            if (!t || !controllable(*t)) return;
            addStatus(rt, x, n, *t, StatusKind::vulnerable,
                      base::make<StatusOptions>({
                          .value = n->p["pct"].asNumber(),
                          .ticks = ticksOf(rt, n->p["seconds"].asNumber()),
                      }));
          },
      .value = [=](base::Ref<Pricer> pr, base::Ref<CNode> n, base::Ref<PriceEnv> env) -> double {
        // The extra share of what a unit takes per second while it is being fought.
        return pr->k("vulnerablePerSecond") * (n->p["pct"].asNumber()) * appliedSeconds(pr, n->p["seconds"].asNumber(), env);
      },
  });
  return value;
}

base::Ref<BlockSpec> visReveal() {
  static thread_local const base::Ref<BlockSpec> value = base::make<BlockSpec>({
      .id = "vis.reveal",
      .axis = "vis",
      .tier = 2,
      .category = Category::effect,
      .status = BlockStatus::done,
      .summary = "Marks a unit as visible to the owner's team for a duration, whatever the fog or cover says.",
      .note = "Area reveals are this block inside an area delivery or a zone (vis.reveal_area and vis.reveal_target of the survey). There is no "
              "stealth yet, so nothing is detected beyond fog and cover.",
      .hostile = true,
      .params =
          {
              {"seconds", seconds(0.5, 30, "Duration.")},
          },
      .slots = {},
      .resolve =
          [=](base::Ref<Rt> rt, base::Ref<CNode> n, base::Ref<FxCtx> c, base::Ref<Exec> x) {
            const auto t = liveUnit(rt, c->targetId);
            if (!t || !controllable(*t)) return;
            // Inside del.self the owner gives its own position away: the other team sees it for the duration.
            addStatus(rt, x, n, *t, StatusKind::reveal,
                      base::make<StatusOptions>({
                          .value = c->self ? 2.0 : 1.0,
                          .ticks = ticksOf(rt, n->p["seconds"].asNumber()),
                      }));
          },
      .value = [=](base::Ref<Pricer> pr, base::Ref<CNode> n, base::Ref<PriceEnv> env) -> double {
        return pr->k("revealPerSecond") * appliedSeconds(pr, n->p["seconds"].asNumber(), env);
      },
  });
  return value;
}

}  // namespace cl::sim
