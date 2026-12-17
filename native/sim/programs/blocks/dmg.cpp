// Damage blocks (dmg.*). Amounts are read when the effect resolves (v2 section 53): stats are the owner's
// current ones, percentages use the target's Integrity at that moment, every tick of damage over time reads again.
#include "sim/programs/blocks/dmg.h"

#include "sim/content/data.h"
#include "sim/context.h"
#include "sim/programs/api.h"
#include "sim/programs/blocks/common.h"
#include "sim/programs/runtimeTypes.h"
#include "sim/programs/scaling.h"
#include "sim/programs/status.h"
#include "sim/programs/types.h"
#include "sim/types.h"

namespace cl::sim {

static ParamSpec TYPE();
static ParamSpec PCT_OF();
static double pctPart(base::Ref<CNode> n, base::Ref<FxCtx> c, base::Ref<Entity> t);
static double pctValue(base::Ref<Pricer> pr, base::Ref<CNode> n);

static ParamSpec TYPE() {
  static thread_local const ParamSpec value = base::make<ParamSpecEnum>({
      .kind = ParamSpecTag::enum_,
      .values = {"tech", "kinetic", "override"},
      .def = "tech",
      .doc = "Damage type: Tech meets Firewall, Kinetic meets Plating, Override ignores both (dmg.true in the survey).",
  });
  return value;
}

static ParamSpec PCT_OF() {
  static thread_local const ParamSpec value = base::make<ParamSpecEnum>({
      .kind = ParamSpecTag::enum_,
      .values = {"none", "max", "current", "missing"},
      .def = "none",
      .doc = "Adds a share of the target's maximum, current or missing Integrity (dmg.pct_hp in the survey).",
  });
  return value;
}

static double pctPart(base::Ref<CNode> n, base::Ref<FxCtx> c, base::Ref<Entity> t) {
  const std::string of = n->p["pctOf"].asString();
  if (of == "none") return 0;
  const double base_ = of == "max" ? t->maxHp : of == "current" ? t->hp : t->maxHp - t->hp;
  const double part = n->p["pct"].asNumber() * base::max(0, base_) * c->mul;
  // Against anything but Operatives the percentage part is capped, so that it does not delete structures and camps.
  return t->kind == EntityKind::operative ? part : base::min(part, n->p["pctCap"].asNumber());
}

static double pctValue(base::Ref<Pricer> pr, base::Ref<CNode> n) {
  const std::string of = n->p["pctOf"].asString();
  if (of == "none") return 0;
  const double share = of == "max" ? 1 : of == "current" ? pr->k("pctRefCurrent") : pr->k("pctRefMissing");
  return n->p["pct"].asNumber() * pr->k("refTargetIntegrity") * share * pr->mul;
}

base::Ref<BlockSpec> dmgDirect() {
  static thread_local const base::Ref<BlockSpec> value = base::make<BlockSpec>({
      .id = "dmg.direct",
      .axis = "dmg",
      .tier = 1,
      .category = Category::effect,
      .status = BlockStatus::done,
      .summary = "Damage from a flat value and scaling parts (Weapon Power, Compute, own Integrity, stacks, distance travelled), plus an optional "
                 "share of the target's Integrity.",
      .note = "Covers dmg.pct_hp, dmg.true (type override) and dmg.distance of the survey as parameters. Program damage against structures is halved "
              "(balance: programs.structureDamageFactor).",
      .hostile = true,
      .params =
          {
              {"amount", base::make<ParamSpecAmount>({
                             .kind = ParamSpecTag::amount,
                             .max = 5000,
                             .def = 0,
                             .doc = "Flat damage, or an object with flat, weaponPower, compute, maxIntegrity, plating, firewall, perStack, perMetre.",
                         })},
              {"type", TYPE()},
              {"pctOf", PCT_OF()},
              {"pct", base::make<ParamSpecNumber>({
                          .kind = ParamSpecTag::number,
                          .min = 0,
                          .max = 0.5,
                          .def = 0,
                          .unit = "share",
                          .doc = "Share of the target's Integrity added as damage.",
                      })},
              {"pctCap", base::make<ParamSpecNumber>({
                             .kind = ParamSpecTag::number,
                             .min = 0,
                             .max = 5000,
                             .def = 300,
                             .unit = "damage",
                             .doc = "Cap of the percentage part against anything but Operatives.",
                         })},
          },
      .slots = {},
      .check =
          [=](base::Ref<CNode> n, base::Array<base::Ref<CNode>> /*nodes*/, base::Fn<void(std::string)> err) {
            const auto a = base::fromJson<base::Ref<Amount>>(n->p["amount"]);
            const bool hasPct = n->p["pctOf"].asString() != "none" && (n->p["pct"].asNumber() > 0 || (n->scales && n->scales->has("pct")));
            if (!amountHasValue(a) && !hasPct) err("deals no damage: give it an amount or a percentage");
          },
      .resolve =
          [=](base::Ref<Rt> rt, base::Ref<CNode> n, base::Ref<FxCtx> c, base::Ref<Exec> x) {
            const auto t = liveUnit(rt, c->targetId);
            if (!t) return;
            const double amount = evalAmount(rt, x, c, base::fromJson<base::Ref<Amount>>(n->p["amount"]), 5000) + pctPart(n, c, *t);
            dealDamage(rt, x, n, *t, amount, *base::enumFrom<DamageType>(n->p["type"].asString()), true);
          },
      .value =
          [=](base::Ref<Pricer> pr, base::Ref<CNode> n, base::Ref<PriceEnv> /*env*/) {
            return (pr->amount(base::fromJson<base::Ref<Amount>>(n->p["amount"]), n) + pctValue(pr, n)) * arrives(pr, n->p["type"].asString());
          },
      .countsAsHit = true,
      .pve = true,
  });
  return value;
}

base::Ref<BlockSpec> dmgDot() {
  static thread_local const base::Ref<BlockSpec> value = base::make<BlockSpec>({
      .id = "dmg.dot",
      .axis = "dmg",
      .tier = 1,
      .category = Category::effect,
      .status = BlockStatus::done,
      .summary = "Damage over time: an amount per second for a duration, dealt in pulses.",
      .note = "Every pulse reads the owner's stats and the target's Integrity anew. Applying it again to the same unit refreshes the duration; it "
              "does not stack with itself. Pulses are not hits: they do not recharge and do not trigger on-hit Daemons.",
      .hostile = true,
      .params =
          {
              {"amount", base::make<ParamSpecAmount>({
                             .kind = ParamSpecTag::amount,
                             .max = 1000,
                             .def = 0,
                             .doc = "Damage per second (same parts as dmg.direct).",
                         })},
              {"seconds", seconds(0.5, 20, "Duration.")},
              {"interval", seconds(0.25, 2, "Time between two pulses.", 0.5)},
              {"type", TYPE()},
              {"pctOf", PCT_OF()},
              {"pct", base::make<ParamSpecNumber>({
                          .kind = ParamSpecTag::number,
                          .min = 0,
                          .max = 0.2,
                          .def = 0,
                          .unit = "share per second",
                          .doc = "Share of the target's Integrity per second.",
                      })},
              {"pctCap", base::make<ParamSpecNumber>({
                             .kind = ParamSpecTag::number,
                             .min = 0,
                             .max = 1000,
                             .def = 60,
                             .unit = "damage per second",
                             .doc = "Cap of the percentage part against anything but Operatives.",
                         })},
          },
      .slots = {},
      .check =
          [=](const base::Ref<CNode> n, const base::Array<base::Ref<CNode>> /*nodes*/, const base::Fn<void(std::string)> err) {
            const base::Ref<Amount> a = base::fromJson<base::Ref<Amount>>(n->p["amount"]);
            const bool hasPct = n->p["pctOf"].asString() != "none" && (n->p["pct"].asNumber() > 0 || (n->scales.has() && n->scales->has("pct")));
            if (!amountHasValue(a) && !hasPct) err("deals no damage: give it an amount or a percentage");
          },
      .resolve =
          [=](const base::Ref<Rt> rt, const base::Ref<CNode> n, const base::Ref<FxCtx> c, const base::Ref<Exec> x) {
            const base::Opt<base::Ref<Entity>> t = liveUnit(rt, c->targetId);
            if (!t) return;
            addStatus(
                rt, x, n, *t, StatusKind::dot,
                base::make<StatusOptions>(
                    {.value = 0, .ticks = ticksOf(rt, n->p["seconds"].asNumber()), .interval = ticksOf(rt, n->p["interval"].asNumber()), .c = c}));
          },
      .value =
          [=](const base::Ref<Pricer> pr, const base::Ref<CNode> n, const base::Ref<PriceEnv> env) {
            const double perSecond = pr->amount(base::fromJson<base::Ref<Amount>>(n->p["amount"]), n) + pctValue(pr, n);
            const double cadence = 1 + 0.08 / (0.25 + n->p["interval"].asNumber());
            return perSecond * appliedSeconds(pr, n->p["seconds"].asNumber(), env) * arrives(pr, n->p["type"].asString()) * pr->k("dotFactor") *
                   cadence;
          },
      .pulse =
          [=](const base::Ref<Rt> rt, const base::Ref<CNode> n, const base::Ref<Status> s, const base::Ref<Entity> t) {
            // The context of the hit that applied it: distance, stacks and falloff stay as delivered.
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
            const double perSecond = evalAmount(rt, s->exec, c, base::fromJson<base::Ref<Amount>>(n->p["amount"]), 2000) + pctPart(n, c, t);
            dealDamage(rt, s->exec, n, t, (perSecond * s->interval) / rt->ctx->rules->tickRate, *base::enumFrom<DamageType>(n->p["type"].asString()),
                       false);
          },
      .pve = true,
  });
  return value;
}

base::Ref<BlockSpec> dmgExecute() {
  static thread_local const base::Ref<BlockSpec> value = base::make<BlockSpec>({
      .id = "dmg.execute",
      .axis = "dmg",
      .tier = 2,
      .category = Category::effect,
      .status = BlockStatus::done,
      .summary = "Kills an Operative, Drone or neutral whose Integrity is at or below a share of its maximum.",
      .note = "Dealt as Override damage equal to the unit's Integrity plus its shields. Does nothing above the threshold and nothing to structures.",
      .hostile = true,
      .params =
          {
              {"threshold", base::make<ParamSpecNumber>({
                                .kind = ParamSpecTag::number,
                                .min = 0.02,
                                .max = 0.5,
                                .unit = "share",
                                .doc = "Share of maximum Integrity at or below which the unit dies.",
                            })},
          },
      .slots = {},
      .resolve =
          [=](base::Ref<Rt> rt, base::Ref<CNode> n, base::Ref<FxCtx> c, base::Ref<Exec> x) {
            const auto t = liveUnit(rt, c->targetId);
            if (!t || (*t)->kind == EntityKind::structure || isObjectiveBoss(*t) || isMarchingWrecker(*t) ||
                (*t)->hp > n->p["threshold"].asNumber() * (*t)->maxHp)
              return;
            // Structure damage is halved elsewhere; structures and Wrecker bosses are excluded here, so the amount arrives as written.
            dealDamage(rt, x, n, *t, (*t)->hp + (*t)->shield + 1, DamageType::override_, true);
          },
      .value = [=](base::Ref<Pricer> pr, base::Ref<CNode> n,
                   base::Ref<PriceEnv> /*env*/) { return n->p["threshold"].asNumber() * pr->k("refTargetIntegrity") * pr->k("executeFactor"); },
      .countsAsHit = true,
  });
  return value;
}

}  // namespace cl::sim
