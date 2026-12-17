// Wave 8 Expensive Signature blocks: def.revive, def.rewind, cc.time_stop, cc.banish, frm.stance, st.steal, cd.reset.
#include "sim/programs/blocks/signature.h"
#include "sim/pricing/stats.h"
#include "sim/programs/api.h"
#include "sim/programs/blocks/common.h"
#include "sim/programs/charges.h"
#include "sim/programs/move.h"
#include "sim/programs/runtimeTypes.h"
#include "sim/programs/status.h"
#include "sim/programs/statusHooks.h"
#include "sim/programs/types.h"
#include "sim/programs/zones.h"
#include "sim/systems/events.h"
#include "sim/types.h"

namespace cl::sim {

static base::Array<std::string> CORE_STATS();

static base::Array<std::string> CORE_STATS() {
  static thread_local const base::Array<std::string> value = {"weaponPower", "plating", "firewall"};
  return value;
}

base::Ref<BlockSpec> defRevive() {
  static thread_local const base::Ref<BlockSpec> value = base::make<BlockSpec>({
      .id = "def.revive",
      .axis = "def",
      .tier = 3,
      .category = Category::effect,
      .status = BlockStatus::done,
      .summary = "Places a revive buffer on an Operative for `seconds`; lethal damage prevents death, enters stasis for `delay`, and restores "
                 "`hpPct` Integrity.",
      .note = "Per spec v3 section 7: prevents the death event completely (no kill/assist bounty, no death count, no trg.on_death). Counterplay: "
              "wait out the revive window before lethal, or surround the reviving Operative during the stasis delay.",
      .helpful = true,
      .params =
          {
              {"seconds", seconds(2, 10, "Window during which lethal damage triggers revival.", 4)},
              {"delay", seconds(1.5, 3.5, "Stasis duration while reviving.", 2)},
              {"hpPct", base::make<ParamSpecNumber>({.kind = ParamSpecTag::number,
                                                     .min = 0.3,
                                                     .max = 0.7,
                                                     .def = 0.5,
                                                     .unit = "share",
                                                     .doc = "Share of maximum Integrity restored on revival."})},
          },
      .slots = {},
      .checkProgram =
          [](base::Ref<CNode> /*n*/, base::Array<base::Ref<CNode>> nodes, base::Fn<void(std::string)> err) {
            if (nodes[0]->block == "act.passive" && (nodes[0]->kids.has("charges") ? nodes[0]->kids["charges"].length() : 0) == 0) {
              err("def.revive on an act.passive requires act.charges (an internal cooldown)");
            }
          },
      .resolve =
          [](base::Ref<Rt> rt, base::Ref<CNode> n, base::Ref<FxCtx> c, base::Ref<Exec> x) {
            const auto t = liveUnit(rt, c->targetId);
            if (!t || t->kind != EntityKind::operative) return;
            addStatus(rt, x, n, *t, StatusKind::revive,
                      base::make<StatusOptions>(
                          {.value = n->p["hpPct"].asNumber(), .ticks = ticksOf(rt, n->p["seconds"].asNumber()), .ax = n->p["delay"].asNumber()}));
          },
      .value =
          [](base::Ref<Pricer> pr, base::Ref<CNode> n, base::Ref<PriceEnv> env) {
            const double secs = n->p["seconds"].asNumber();
            const double hpPct = n->p["hpPct"].asNumber();
            const double delay = n->p["delay"].asNumber();
            pr->addUptime(PricerAddUptimeBucket::revive, 1, env);
            const double ehp = pr->stats->integrity * armourFactor(pr);
            const double delayFactor = 1.15 - 0.1 * delay;
            const double teamScale = 1 + 0.15 * base::max(0, pr->foes - 1);
            return (pr->k("reviveBase") + pr->k("reviveHpShare") * hpPct * ehp + pr->k("reviveWindowPerSecond") * secs) *
                   base::max(0.75, delayFactor) * teamScale;
          },
      .pulse =
          [](base::Ref<Rt> rt, base::Ref<CNode> /*n*/, base::Ref<Status> s, base::Ref<Entity> t) {
            if (!t->alive || s->kind != StatusKind::reviving) return;
            const double targetHp = base::min(t->maxHp, base::max(t->hp, t->maxHp * s->value));
            const double gained = targetHp - t->hp;
            t->hp = targetHp;
            if (gained > 0) emitHeal(rt->world, t, gained, ownerOf(rt, s->exec));
          },
  });
  return value;
}

base::Ref<BlockSpec> defRewind() {
  static thread_local const base::Ref<BlockSpec> value = base::make<BlockSpec>({
      .id = "def.rewind",
      .axis = "def",
      .tier = 3,
      .category = Category::action,
      .status = BlockStatus::done,
      .summary = "Rewinds the caster back `seconds` in time, restoring past position and Integrity, cleansing debuffs and dropping homing shots.",
      .note = "Counterplay: silence, stun, suppress or ground the Operative before casting; camp their previous path; cannot cast while disabled or "
              "in stasis.",
      .params =
          {
              {"seconds", seconds(1, 5, "Seconds back to rewind position and Integrity.", 3)},
              {"keepHigherHp",
               base::make<ParamSpecBool>({.kind = ParamSpecTag::bool_,
                                          .def = true,
                                          .doc = "If true, keeps max(current Integrity, past Integrity); if false, restores exact past Integrity."})},
          },
      .slots = {},
      .resolve =
          [](base::Ref<Rt> rt, base::Ref<CNode> n, base::Ref<FxCtx> /*c*/, base::Ref<Exec> x) {
            const auto o = ownerOf(rt, x);
            if (!o->alive || disabled(o) || base::bitAnd(o->cc, base::bitOr(CC_HARD, CC_GROUND)) != 0 || base::bitAnd(o->prot, PROT_STASIS) != 0)
              return;
            const double targetTick = rt->world->tick - ticksOf(rt, n->p["seconds"].asNumber());
            double rx = o->x;
            double ry = o->y;
            double rhp = o->hp;
            const auto h = o->history;
            if (h.length() >= 4) {
              double bestIdx = 0;
              double bestDiff = base::abs(h[0] - targetTick);
              for (double i = 4; i < h.length(); i += 4) {
                const double diff = base::abs(h[i] - targetTick);
                if (diff <= bestDiff) {
                  bestDiff = diff;
                  bestIdx = i;
                }
              }
              rx = h[bestIdx + 1];
              ry = h[bestIdx + 2];
              rhp = h[bestIdx + 3];
            }
            const auto [lx, ly] = landingPoint(rt, o, rx, ry);
            relocate(rt, o, lx, ly, true);
            const double before = o->hp;
            const double nextHp = base::min(o->maxHp, n->p["keepHigherHp"] == true ? base::max(o->hp, rhp) : rhp);
            o->hp = base::max(1, nextHp);
            if (o->hp > before) emitHeal(rt->world, o, o->hp - before, o);
            cleanseStatuses(rt, o, CleanseStatusesScope::all);
            // Drop enemy homing projectiles currently tracking the rewound Operative.
            for (const auto& p : rt->world->entities) {
              if (p->kind == EntityKind::projectile && !p->removed && p->targetId == o->id && p->team != o->team) p->removed = true;
            }
          },
      .value =
          [](base::Ref<Pricer> pr, base::Ref<CNode> n, base::Ref<PriceEnv> /*env*/) {
            const double secs = n->p["seconds"].asNumber();
            const double ehp = pr->stats->integrity * armourFactor(pr);
            const double keepMul = n->p["keepHigherHp"] == true ? 1.15 : 0.9;
            return (pr->k("rewindBase") + pr->k("rewindPerSecond") * secs + pr->k("rewindEhpShare") * ehp) * keepMul;
          },
  });
  return value;
}

base::Ref<BlockSpec> ccTimeStop() {
  static thread_local const base::Ref<BlockSpec> value = base::make<BlockSpec>({
      .id = "cc.time_stop",
      .axis = "cc",
      .tier = 3,
      .category = Category::action,
      .status = BlockStatus::done,
      .summary = "Opens a time-stop dome that freezes every other unit inside (enemies stunned, allies in stasis if `alliesFrozen`) while the caster "
                 "acts freely.",
      .note = "Counterplay: stay spread outside `radius`, dash/blink out during cast wind-up, or fire ranged attacks from outside the dome onto the "
              "caster.",
      .params =
          {
              {"range", metres(0, 14, "Cast range to the centre of the dome.", 8)},
              {"radius", metres(2.5, 6, "Radius of the time-stop dome.", 3.5)},
              {"seconds", seconds(1.5, 4.5, "Duration of the dome.", 2.5)},
              {"alliesFrozen",
               base::make<ParamSpecBool>(
                   {.kind = ParamSpecTag::bool_, .def = true, .doc = "If true, allies inside are also frozen in protective stasis (lowers price)."})},
          },
      .slots = {},
      .resolve =
          [](base::Ref<Rt> rt, base::Ref<CNode> n, base::Ref<FxCtx> c, base::Ref<Exec> x) {
            if (!claimSingleSpawn(rt, x, n, c)) return;
            enforceZoneCap(rt, x->seat, x->prog->id, n->idx, 0);
            const auto [px, py] = aimPoint(n, c, n->p["range"].asNumber());
            const auto k = childCtx(c);
            k->x = px;
            k->y = py;
            spawnZone(rt, x, n, k,
                      base::make<ZoneOptions>({
                          .mode = ZoneOptionsMode::time_stop,
                          .radius = n->p["radius"].asNumber(),
                          .ticks = ticksOf(rt, n->p["seconds"].asNumber()),
                          .first = 0,
                          .interval = 3,
                          .followId = 0,
                          .revealRange = 0,
                          .bothTeams = n->p["alliesFrozen"] == true,
                      }));
          },
      .value =
          [](base::Ref<Pricer> pr, base::Ref<CNode> n, base::Ref<PriceEnv> /*env*/) {
            const double radius = n->p["radius"].asNumber();
            const double secs = n->p["seconds"].asNumber();
            const double area = 3.14159265 * radius * radius;
            const double targets = areaTargets(pr, area) * areaEase(pr, area);
            const double allyDrawback = n->p["alliesFrozen"] == true ? 0.85 : 1.15;
            return pr->k("timeStopPerSecond") * secs * targets * reach(pr, base::max(4, n->p["range"].asNumber())) * allyDrawback;
          },
      .lock = [](base::Ref<Pricer> pr, base::Ref<CNode> n,
                 base::Opt<base::Ref<PriceEnv>> /*env*/) { return base::min(1, (n->p["seconds"].asNumber()) / pr->k("lockSeconds")); },
      .hold =
          [](base::Ref<Pricer> pr, base::Ref<CNode> n, base::Ref<PriceEnv> /*env*/) {
            const double radius = n->p["radius"].asNumber();
            const double area = 3.14159265 * radius * radius;
            return (n->p["seconds"].asNumber()) * areaTargets(pr, area) * (n->p["alliesFrozen"] == true ? 0.85 : 1);
          },
      .aim = AimKind::point,
  });
  return value;
}

base::Ref<BlockSpec> ccBanish() {
  static thread_local const base::Ref<BlockSpec> value = base::make<BlockSpec>({
      .id = "cc.banish",
      .axis = "cc",
      .tier = 3,
      .category = Category::effect,
      .status = BlockStatus::done,
      .summary = "Removes an enemy unit from play in hostile stasis for `seconds` (untargetable, invulnerable, unable to act), optionally running "
                 "`onEnd` upon return.",
      .note = "Counterplay: banished target is invulnerable during the duration; spell shield and CC immunity block it; control resilience and "
              "control fatigue shorten it.",
      .hostile = true,
      .params =
          {
              {"seconds", seconds(1, 4, "Duration of banishment.", 2)},
          },
      .slots =
          {
              {"onEnd", placeSlot("optional effect at the target's position when banishment ends")},
          },
      .resolve =
          [](base::Ref<Rt> rt, base::Ref<CNode> n, base::Ref<FxCtx> c, base::Ref<Exec> x) {
            const auto t = liveUnit(rt, c->targetId);
            if (!t || !controllable(*t) || isObjectiveBoss(*t) || isMarchingWrecker(*t) || isCcImmune(*t)) return;
            const double lasts = hardControlTicks(rt, x, n, *t, ccTicks(*t, ticksOf(rt, n->p["seconds"].asNumber())));
            addStatus(rt, x, n, *t, StatusKind::stasis, base::make<StatusOptions>({.value = 1, .ticks = lasts, .interval = lasts, .c = c}));
          },
      .price =
          [](base::Ref<Pricer> pr, base::Ref<CNode> n, base::Ref<PriceEnv> env) {
            const double secs = n->p["seconds"].asNumber();
            pr->addControl(n, env, 0.65 * secs, 0.8);
            const double base_ = pr->k("banishPerSecond") * secs * env->w;
            const double end = pr->slot(n, "onEnd", scale(env, 0.9));
            return base_ + end;
          },
      .pulse =
          [](base::Ref<Rt> rt, base::Ref<CNode> n, base::Ref<Status> s, base::Ref<Entity> t) {
            const auto k = childCtx(base::make<FxCtx>({.targetId = t->id,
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
                                                       .hold = false}));
            run(rt, s->exec, n, "onEnd", k);
          },
  });
  return value;
}

base::Ref<BlockSpec> frmStance() {
  static thread_local const base::Ref<BlockSpec> value = base::make<BlockSpec>({
      .id = "frm.stance",
      .axis = "frm",
      .tier = 3,
      .category = Category::effect,
      .status = BlockStatus::done,
      .summary = "Switches into an asymmetric combat stance: raises `gainStat` by `gainAmount` while trading away `tradeAmount` of `tradeStat`.",
      .note = "Counterplay: exploit the lowered `tradeStat` (e.g. burst an Assault stance that traded Plating, or out-trade a Bulwark stance that "
              "gave up Weapon Power).",
      .helpful = true,
      .params =
          {
              {"gainStat",
               base::make<ParamSpecEnum>(
                   {.kind = ParamSpecTag::enum_, .values = CORE_STATS(), .def = "weaponPower", .doc = "Stat increased while in this stance."})},
              {"gainAmount",
               base::make<ParamSpecNumber>(
                   {.kind = ParamSpecTag::number, .min = 5, .max = 120, .def = 30, .unit = "points", .doc = "Points added to gainStat."})},
              {"tradeStat",
               base::make<ParamSpecEnum>(
                   {.kind = ParamSpecTag::enum_, .values = CORE_STATS(), .def = "plating", .doc = "Stat reduced as the stance trade-off."})},
              {"tradeAmount",
               base::make<ParamSpecNumber>(
                   {.kind = ParamSpecTag::number, .min = 5, .max = 120, .def = 20, .unit = "points", .doc = "Points traded away from tradeStat."})},
              {"seconds", seconds(2, 30, "Duration outside an always-on passive or toggle.", 6)},
          },
      .slots = {},
      .check =
          [](base::Ref<CNode> n, base::Array<base::Ref<CNode>> /*nodes*/, base::Fn<void(std::string)> err) {
            if (n->p["gainStat"] == n->p["tradeStat"]) err("frm.stance gainStat and tradeStat must be different stats");
          },
      .resolve =
          [](base::Ref<Rt> rt, base::Ref<CNode> n, base::Ref<FxCtx> c, base::Ref<Exec> x) {
            const auto t = liveUnit(rt, c->targetId);
            if (!t || !controllable(*t)) return;
            const double ticks = holdTicks(rt, c, n->p["seconds"].asNumber());
            // Single active stance per caster at a time: activating a new stance replaces any earlier stance.
            addStatus(rt, x, n, *t, StatusKind::buff,
                      base::make<StatusOptions>({.value = n->p["gainAmount"].asNumber(),
                                                 .ticks = ticks,
                                                 .stat = n->p["gainStat"].asString(),
                                                 .key = base::cat(x->seat, ":stance:g")}));
            addStatus(rt, x, n, *t, StatusKind::debuff,
                      base::make<StatusOptions>({.value = n->p["tradeAmount"].asNumber(),
                                                 .ticks = ticks,
                                                 .stat = n->p["tradeStat"].asString(),
                                                 .key = base::cat(x->seat, ":stance:t")}));
          },
      .value =
          [](base::Ref<Pricer> pr, base::Ref<CNode> n, base::Ref<PriceEnv> env) {
            const std::string gainStat = n->p["gainStat"].asString();
            const double gainAmount = n->p["gainAmount"].asNumber();
            const std::string tradeStat = n->p["tradeStat"].asString();
            const double tradeAmount = n->p["tradeAmount"].asNumber();
            if (pr->holding) {
              pr->standing(gainStat, gainAmount);
              pr->standing(tradeStat, -tradeAmount);
              return pr->k("stanceSwitchFee") / (1 + 0.015 * tradeAmount);
            }
            const double up = buffUptime(pr, n->p["seconds"].asNumber(), env);
            pr->timedBuff(gainStat, gainAmount, up);
            const double baseVal = tradeStat == "weaponPower" ? pr->baseStats->weaponPower
                                   : tradeStat == "compute"   ? pr->baseStats->compute
                                   : tradeStat == "plating"   ? pr->baseStats->plating
                                                              : pr->baseStats->firewall;
            const double effTrade = tradeAmount <= baseVal ? tradeAmount : baseVal + 0.04 * (tradeAmount - baseVal);
            const double gainVal = pr->timedStatValue(gainStat, gainAmount, up);
            // Evaluate trade-off loss at regulation baseline (capped at 16% of gainVal) so buying Integrity never
            // subsidises a Plating/Firewall stance trade-off, while higher tradeAmount still discounts smoothly.
            const double regLoss =
                effTrade > 0
                    ? tradeStat == "weaponPower" ? effTrade * 60 * pr->k("attackOnOperatives") *
                                                       (pr->rules->mitigationBase / (pr->rules->mitigationBase + pr->k("refTargetPlating")))
                      : tradeStat == "plating"
                          ? pr->rules->operative->maxHp * ((pr->k("kineticShare") * effTrade) / pr->rules->mitigationBase) * pr->k("ehpUsesPerMinute")
                      : tradeStat == "firewall"
                          ? pr->rules->operative->maxHp * (((1 - pr->k("kineticShare")) * effTrade) / pr->rules->mitigationBase) *
                                pr->k("ehpUsesPerMinute")
                          : 0
                    : 0;
            const double net = gainVal - boundedDiscount(0.28 * regLoss, 0.16 * gainVal);
            const double perUse = pr->sustained ? 1 : base::max(1e-9, pr->g);
            const double effW = base::max(1e-9, env->w > 0 ? env->w : env->fire);
            const double minFee = pr->k("stanceSwitchFee") / (1 + 0.015 * tradeAmount);
            return base::max(minFee, (net * up * base::max(1, effW) * env->units) / (perUse * effW));
          },
      .sustainable = true,
  });
  return value;
}

base::Ref<BlockSpec> stSteal() {
  static thread_local const base::Ref<BlockSpec> value = base::make<BlockSpec>({
      .id = "st.steal",
      .axis = "st",
      .tier = 3,
      .category = Category::effect,
      .status = BlockStatus::done,
      .summary = "Drains a share plus flat points of a stat from the target and grants the same bonus to the caster for `seconds`.",
      .note = "Counterplay: spell shield blocks the steal; def.cleanse (scope `all`) removes the debuff on the target; disengage until the duration "
              "expires.",
      .hostile = true,
      .params =
          {
              {"stat", base::make<ParamSpecEnum>({.kind = ParamSpecTag::enum_,
                                                  .values = CORE_STATS(),
                                                  .def = "weaponPower",
                                                  .doc = "Stat drained from the target and given to the caster."})},
              {"pct", base::make<ParamSpecNumber>({.kind = ParamSpecTag::number,
                                                   .min = 0.05,
                                                   .max = 0.3,
                                                   .def = 0.15,
                                                   .unit = "share",
                                                   .doc = "Share of the target's stat drained."})},
              {"flat", base::make<ParamSpecNumber>(
                           {.kind = ParamSpecTag::number, .min = 0, .max = 60, .def = 10, .unit = "points", .doc = "Flat stat points drained."})},
              {"seconds", seconds(2, 12, "Duration of the stat transfer.", 5)},
          },
      .slots = {},
      .resolve =
          [](base::Ref<Rt> rt, base::Ref<CNode> n, base::Ref<FxCtx> c, base::Ref<Exec> x) {
            const auto t = liveUnit(rt, c->targetId);
            const auto o = ownerOf(rt, x);
            // Operatives only: cannot drain stats from Drones, camp monsters, Wrecker, or structures.
            if (!t || t->kind != EntityKind::operative || !o->alive) return;
            const std::string stat = n->p["stat"].asString();
            const double targetVal = stat == "weaponPower" ? t->atkDamage : stat == "plating" ? t->plating : t->firewall;
            const double amt = base::min(200, (n->p["flat"].asNumber()) + base::max(0, targetVal) * (n->p["pct"].asNumber()));
            if (amt <= 0) return;
            const double ticks = ticksOf(rt, n->p["seconds"].asNumber());
            addStatus(rt, x, n, *t, StatusKind::debuff,
                      base::make<StatusOptions>({.value = amt, .ticks = ticks, .stat = stat, .key = base::cat(x->seat, ":steal:d:", x->prog->id)}));
            addStatus(rt, x, n, o, StatusKind::buff,
                      base::make<StatusOptions>({.value = amt, .ticks = ticks, .stat = stat, .key = base::cat(x->seat, ":steal:b:", x->prog->id)}));
          },
      .value =
          [](base::Ref<Pricer> pr, base::Ref<CNode> n, base::Ref<PriceEnv> env) {
            const std::string stat = n->p["stat"].asString();
            const double refStat = stat == "weaponPower" ? 80 : 40;
            const double amt = (n->p["flat"].asNumber()) + refStat * (n->p["pct"].asNumber());
            const double secs = appliedSeconds(pr, n->p["seconds"].asNumber(), env);
            const double up = buffUptime(pr, n->p["seconds"].asNumber(), env);
            pr->timedBuff(stat, amt, up);
            const double debuff = pr->k(base::cat("debuff.", stat)) * amt * secs;
            const double buff = pr->timedStatValue(stat, amt, up, PricerTimedStatValuePart::fight) * base::min(1, secs / (60 * pr->k("fightShare"))) *
                                pr->k("buffShare");
            return debuff + buff;
          },
  });
  return value;
}

base::Ref<BlockSpec> cdReset() {
  static thread_local const base::Ref<BlockSpec> value = base::make<BlockSpec>({
      .id = "cd.reset",
      .axis = "cd",
      .tier = 3,
      .category = Category::action,
      .status = BlockStatus::done,
      .summary = "Immediately restores `charges` full charges on every other equipped Program (excluding other cd.reset Programs).",
      .note = "Counterplay: very high Credit price and long recharge; cannot reset itself or another cd.reset Program (no infinite loops); resource "
              "costs still apply to refreshed casts.",
      .params =
          {
              {"charges", base::make<ParamSpecNumber>({.kind = ParamSpecTag::number,
                                                       .min = 1,
                                                       .max = 3,
                                                       .def = 1,
                                                       .integer = true,
                                                       .unit = "charges",
                                                       .doc = "Charges restored to every other Program (up to each Program's max)."})},
          },
      .slots = {},
      .resolve =
          [](base::Ref<Rt> rt, base::Ref<CNode> n, base::Ref<FxCtx> /*c*/, base::Ref<Exec> x) {
            const auto player = rt->world->players[x->seat];
            const double gain = n->p["charges"].asNumber();
            for (const auto& ps : player->programs) {
              if (ps->prog->id == x->prog->id || ps->prog->maxCharges == 0) continue;
              if (ps->prog->nodes.some([](base::Ref<CNode> nd) { return nd->block == "cd.reset"; })) continue;
              addFill(ps, gain);
            }
          },
      .price =
          [](base::Ref<Pricer> pr, base::Ref<CNode> n, base::Ref<PriceEnv> env) {
            const double gain = n->p["charges"].asNumber();
            const double w = env->w > 0 ? env->w : env->fire;
            pr->boost(n, "reset", 0, gain, env->n > 0 ? env->n : env->fire, n->hasUnit);
            const double base_ = pr->k("cdResetBase") * gain * w;
            pr->note(n, "cooldown reset", base_);
            return base_;
          },
  });
  return value;
}

}  // namespace cl::sim
