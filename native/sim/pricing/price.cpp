// The price function P(E): one pure price for a whole build (Augments, Programs, and retained Programs),
// orchestrating standing stats (stats.ts), per-Program passes (pass.ts), and cross-build synergies (synergy.ts).

#include "sim/pricing/price.h"

#include "sim/pricing/synergy.h"
#include "sim/programs/runtimeTypes.h"

namespace cl::sim {

static double programRuntimeCost(base::Ref<PriceContext> pc, base::Ref<ProgramPass> p);
static bool sameStandingAdds(base::Array<base::Ref<CachedPass1StandingAdds>> a, base::Array<base::Ref<CachedPass1StandingAdds>> b);
static bool sameTimedAdds(base::Array<base::Ref<CachedPass1TimedAdds>> a, base::Array<base::Ref<CachedPass1TimedAdds>> b);
static double computeOneProgramCredits(base::Ref<PriceContext> pc, base::Ref<ProgramPass> p, double heldVal, double extraDrawbackFlat);
static base::Array<base::Ref<CompiledProgram>> SINGLE_PROG();
static base::Ref<CachedPass1> SINGLE_P1();
static base::Null<base::Ref<PriceBreakdown>> trySingleProgramDelta(base::Ref<PriceContext> pc, base::Array<base::Ref<CompiledProgram>> programs,
                                                                   base::Ref<Standing> purchased, base::Ref<PriceBuildCache> cache);

static double programRuntimeCost(base::Ref<PriceContext> pc, base::Ref<ProgramPass> p) {
  const auto k = [&](std::string name) {
    return coefficient(pc, name);
  };
  const auto root = p->prog->nodes[0];
  const auto costKids = root->kids.get("cost");
  const auto costNode = costKids && costKids->length() > 0 ? base::Null<base::Ref<CNode>>(p->prog->nodes[(*costKids)[0]]) : base::none;
  const auto upkeepKids = p->prog->kind == ProgramKind::toggle ? root->kids.get("upkeep") : base::none;
  const auto upkeepNode = upkeepKids && upkeepKids->length() > 0 ? base::Null<base::Ref<CNode>>(p->prog->nodes[(*upkeepKids)[0]]) : base::none;
  if (!costNode && !upkeepNode) return 0;

  const double toggleSecPerMin = 60 * k("toggleUptime");
  const double toggleUpK = toggleSecPerMin * k("fightShare");
  const double cInt = costNode ? costNode->p["integrity"].asNumber() : 0;
  const double cBw = costNode ? costNode->p["bandwidth"].asNumber() : 0;
  const double cEn = costNode ? costNode->p["energy"].asNumber() : 0;
  const double uInt = upkeepNode ? upkeepNode->p["integrity"].asNumber() : 0;
  const double uBw = upkeepNode ? upkeepNode->p["bandwidth"].asNumber() : 0;
  const double uEn = upkeepNode ? upkeepNode->p["energy"].asNumber() : 0;

  // Runtime costs constrain play only in proportion to how much of the regulation Operative's free per-minute
  // regeneration plus starting pool reserve this Program demands (closes low-cadence free-cost arbitrage across
  // Bandwidth, Energy, and Integrity; run-05 h12-3, run-08 h15-13).
  const double regBw = base::max(1, pc->rules->bandwidth->regen * pc->rules->tickRate * 60);
  const double regEn = base::max(1, pc->rules->energy->regen * pc->rules->tickRate * 60);
  const double regInt = base::max(1, pc->rules->operative->regen * pc->rules->tickRate * 60);
  const double bwSupply = regBw + pc->rules->bandwidth->max * 0.75;
  const double enSupply = regEn + pc->rules->energy->max * 0.75;
  const double intSupply = regInt + pc->rules->operative->maxHp * 0.25;
  const double bwDemand = p->uses * cBw + uBw * toggleSecPerMin;
  const double enDemand = p->uses * cEn + uEn * toggleSecPerMin;
  const double intDemand = p->uses * cInt + uInt * toggleSecPerMin;
  const double scale = k("resourceDemandScale");
  const double floor = 0.19;
  const double bwFactor = bwDemand > 0 ? floor + base::max(0, scale - floor) * (bwDemand / (bwDemand + bwSupply)) : 0;
  const double enFactor = enDemand > 0 ? floor + base::max(0, scale - floor) * (enDemand / (enDemand + enSupply)) : 0;
  const double intFactor = intDemand > 0 ? floor + base::max(0, scale - floor) * (intDemand / (intDemand + intSupply)) : 0;

  const double intUnits = (p->g * cInt + uInt * toggleUpK) * k("integrityCostValue") * intFactor;
  const double bwUnits = (p->g * cBw + uBw * toggleUpK) * k("bandwidthValue") * bwFactor;
  const double enUnits = (p->g * cEn + uEn * toggleUpK) * k("energyValue") * enFactor;
  return intUnits + bwUnits + enUnits;
}

static bool sameStandingAdds(base::Array<base::Ref<CachedPass1StandingAdds>> a, base::Array<base::Ref<CachedPass1StandingAdds>> b) {
  if (a.length() != b.length()) return false;
  for (double i = 0; i < a.length(); i++)
    if (a[i]->stat != b[i]->stat || a[i]->amount != b[i]->amount) return false;
  return true;
}

static bool sameTimedAdds(base::Array<base::Ref<CachedPass1TimedAdds>> a, base::Array<base::Ref<CachedPass1TimedAdds>> b) {
  if (a.length() != b.length()) return false;
  for (double i = 0; i < a.length(); i++)
    if (a[i]->stat != b[i]->stat || a[i]->amount != b[i]->amount || a[i]->uptime != b[i]->uptime) return false;
  return true;
}

static double computeOneProgramCredits(base::Ref<PriceContext> pc, base::Ref<ProgramPass> p, double heldVal, double extraDrawbackFlat) {
  const auto k = [&](std::string name) {
    return coefficient(pc, name);
  };
  const auto C = k("creditsPerValue");
  const auto baseFee = k("programFloor");
  const auto drawbackCapK = k("drawbackCap");
  const auto creditCostFactor = (k("creditCostMinutes") * k("creditCostShare")) / C;
  const auto creditCostCapK = k("creditCostCap");
  const auto costDiscountCapK = k("costDiscountCap");
  const auto storedChargeFeeK = k("storedChargeFee");
  const auto extraSourceFeeK = k("extraSourceFee");
  const auto positive = p->g * p->perUse + p->flat;
  const auto capBase = base::max(0, positive + heldVal);
  const auto rawDrawback = -(p->g * p->drawbackPerUse + p->drawbackFlat + extraDrawbackFlat);
  const auto drawback = -boundedDiscount(rawDrawback, drawbackCapK * capBase);
  double cost = programRuntimeCost(pc, p);
  const auto rawCreditCost = p->prog->cost->credits * p->g * creditCostFactor;
  const auto creditCost = boundedDiscount(rawCreditCost, creditCostCapK * capBase);
  const auto asked = cost + creditCost;
  cost = boundedDiscount(asked, costDiscountCapK * capBase);
  const auto rawUnits = positive + drawback - cost;
  const auto bankCredits = p->prog->maxCharges > 1 ? storedChargeFeeK * (p->prog->maxCharges - 1) : 0;
  const auto extraSources = p->prog->sources.length() > 1 ? extraSourceFeeK * (p->prog->sources.length() - 1) : 0;
  const auto computeFee = p->computePotential > 0 ? C * p->computePotential * base::max(0.5, p->g) : 0;
  const auto scaleFee = p->scalePotential > 0 ? C * p->scalePotential * k("scalePotentialFee") : 0;
  const auto variableCredits = C * (rawUnits + extraSources) + bankCredits + computeFee + scaleFee;
  const auto minVariable = heldVal > 0 ? -0.85 * C * heldVal : 0;
  return baseFee + base::max(minVariable, variableCredits);
}

static base::Array<base::Ref<CompiledProgram>> SINGLE_PROG() {
  static thread_local const base::Array<base::Ref<CompiledProgram>> value{};
  return value;
}

static base::Ref<CachedPass1> SINGLE_P1() {
  static thread_local const auto value = base::make<CachedPass1>({.standingAdds = {}, .timedAdds = {}});
  return value;
}

/**
 * Exact O(1)-Pass fast path for `buildCatalogue` steps that replace a single Program without changing
 * standing/timed stat bonuses or build-wide active cast summaries. Returns null to fall back to full `priceBuild`.
 */
static base::Null<base::Ref<PriceBreakdown>> trySingleProgramDelta(base::Ref<PriceContext> pc, base::Array<base::Ref<CompiledProgram>> programs,
                                                                   base::Ref<Standing> purchased, base::Ref<PriceBuildCache> cache) {
  const auto snap = cache->baseSnapshot;
  if (!snap || programs.length() != snap->programs.length() || snap->hasSelfSilence) return base::none;
  double changedIdx = -1;
  for (double i = 0; i < programs.length(); i++) {
    if (programs[i] != snap->programs[i]) {
      if (changedIdx >= 0) return base::none;
      changedIdx = i;
    }
  }
  if (changedIdx < 0) {
    return base::make<PriceBreakdown>({.total = snap->total, .augments = snap->augmentCredits, .programs = {}, .lines = {}, .standing = snap->stats});
  }
  const auto oldProg = snap->programs[changedIdx];
  const auto newProg = programs[changedIdx];
  if (!snap->needsActiveSummary && usesActiveSummary(newProg)) return base::none;
  const auto activeSummary = base::make<ActiveSummary>({
      .needs = snap->needsActiveSummary,
      .count = snap->activeCount,
      .uses = snap->activeUses,
      .g = snap->activeG,
      .directHitG = snap->directHitG,
  });
  if (snap->needsActiveSummary && (oldProg->kind != ProgramKind::passive || newProg->kind != ProgramKind::passive)) {
    if ((oldProg->kind == ProgramKind::passive) != (newProg->kind == ProgramKind::passive)) return base::none;
    const auto rOld1 = computeActiveRate(pc, purchased, purchased, oldProg);
    const auto rNew1 = computeActiveRate(pc, purchased, purchased, newProg);
    if (rOld1->uses != rNew1->uses || rOld1->g != rNew1->g || rOld1->directHit != rNew1->directHit) return base::none;
    const auto rOld2 = computeActiveRate(pc, snap->fightStats, purchased, oldProg);
    const auto rNew2 = computeActiveRate(pc, snap->fightStats, purchased, newProg);
    if (rOld2->uses != rNew2->uses || rOld2->g != rNew2->g || rOld2->directHit != rNew2->directHit) return base::none;
  }
  SINGLE_PROG().setLength(1);
  SINGLE_PROG().set(0, newProg);
  if (oldProg->hasPass1Stats != false || newProg->hasPass1Stats != false) {
    const auto slot = cache->pass1.get(oldProg);
    const base::Opt<base::Ref<CachedPass1>> oldP1 = slot ? base::Opt<base::Ref<CachedPass1>>(slot->val) : base::none;
    if (!oldP1) return base::none;
    SINGLE_P1()->standingAdds = {};
    SINGLE_P1()->timedAdds = {};
    passBuild(pc, purchased, purchased, purchased, SINGLE_PROG(), 1, base::none, base::none, base::none, base::none, false, activeSummary,
              SINGLE_P1());
    if (!sameStandingAdds(SINGLE_P1()->standingAdds, oldP1->standingAdds) || !sameTimedAdds(SINGLE_P1()->timedAdds, oldP1->timedAdds)) {
      return base::none;
    }
  }
  const auto newPasses =
      passBuild(pc, snap->fightStats, purchased, snap->stats, SINGLE_PROG(), 1, base::none, base::none, base::none, base::none, false, activeSummary);
  const auto newPass = newPasses[0];
  if (newPass->selfSilence.length() > 0) return base::none;
  const double newProgCredits = computeOneProgramCredits(pc, newPass, snap->heldValueOfProg.get(changedIdx).orElse(0), 0);
  const auto workPasses = snap->workPasses;
  workPasses.set(changedIdx, newPass);
  const double syn = applySynergies(pc, snap->fightStats, workPasses, {}, {}, false);
  workPasses.set(changedIdx, snap->passes[changedIdx]);
  const double total = snap->augmentCredits + snap->programTotal - snap->programCredits[changedIdx] + newProgCredits + syn;
  return base::make<PriceBreakdown>(
      {.total = base::max(0, base::round(total)), .augments = snap->augmentCredits, .programs = {}, .lines = {}, .standing = snap->stats});
}

/**
 * P(E) with its breakdown. `equipped` are the equipped Programs; `kept` are Programs no longer equipped that
 * still fund live sustained effects. Both are part of E and priced the same way. Innate Programs are excluded.
 */
base::Ref<PriceBreakdown> priceBuild(base::Ref<PriceContext> pc, base::Record<double> augments, base::Array<base::Ref<CompiledProgram>> equipped,
                                     base::Array<base::Ref<CompiledProgram>> kept, base::Opt<base::Ref<PriceBuildCache>> cache, bool totalOnly) {
  const auto k = [&](std::string name) {
    return coefficient(pc, name);
  };
  const double C = k("creditsPerValue");
  const auto programs = equipped.some([&](base::Ref<CompiledProgram> p) { return p->innate == true; })
                            ? equipped.filter([&](base::Ref<CompiledProgram> p) { return p->innate != true; })
                            : equipped;
  const auto retained = kept.some([&](base::Ref<CompiledProgram> p) { return p->innate == true; })
                            ? kept.filter([&](base::Ref<CompiledProgram> p) { return p->innate != true; })
                            : kept;
  const auto all = retained.length() > 0 ? programs.concat(retained) : programs;
  const auto purchased =
      cache && cache->baseAugments == augments && cache->basePurchased != base::none ? *cache->basePurchased : standingStats(pc->rules, augments);
  if (cache && cache->recording && cache->baseAugments == base::none) {
    cache->baseAugments = augments;
    cache->basePurchased = purchased;
  }
  if (totalOnly && cache && !cache->recording && retained.length() == 0 && cache->baseAugments == augments) {
    const auto fast = trySingleProgramDelta(pc, all, purchased, *cache);
    if (fast != base::none) return *fast;
  }
  const bool collectLines = !totalOnly || (cache != base::none && cache->recording);
  // Pass 1 collects positive always-on stat bonuses (into `stats`) and uptime-weighted timed stat buffs (`fightStats`).
  const auto stats = base::make<Standing>(*purchased);
  const base::Record<double> timedDelta{};
  const auto heldValueOfProg = base::Array<double>::filled(all.length(), 0);
  passBuild(pc, purchased, purchased, purchased, all, programs.length(), stats, timedDelta, heldValueOfProg, cache, false);
  const auto fightStats = base::make<Standing>(*stats);
  for (const auto& stat : timedDelta.keys()) addStat(fightStats, stat, timedDelta[stat]);
  const base::Opt<base::Ref<ActiveSummary>> summaryOut =
      cache && cache->recording && retained.length() == 0
          ? base::Opt<base::Ref<ActiveSummary>>(base::make<ActiveSummary>({.needs = false, .count = 0, .uses = 0, .g = 0, .directHitG = 0}))
          : base::none;
  const auto passes = passBuild(pc, fightStats, purchased, stats, all, programs.length(), base::none, base::none, base::none, cache, collectLines,
                                base::none, base::none, summaryOut);

  const bool detailed = !totalOnly;
  const base::Array<base::Ref<PriceLine>> lines{};
  const auto base_ = pc->baseTerms.has() ? *pc->baseTerms : statTerms(pc, standingStats(pc->rules, {}));
  const auto have = statTerms(pc, stats);
  double augmentCredits = 0;
  for (const auto& name : STAT_TERMS()) {
    const double credits = C * (base::field<double>(have, name) - base::field<double>(base_, name));
    augmentCredits += credits;
    if (detailed && credits != 0) lines.push(base::make<PriceLine>({.program = "", .path = "stats", .block = "", .term = name, .credits = credits}));
  }

  // Self-silence drawback: priced against the other active Programs it keeps from being cast.
  const double fightSecondsPerMinute = 60 * k("fightShare");
  const auto extraDrawbackFlat = base::Array<double>::filled(passes.length(), 0);
  bool hasSelfSilence = false;
  double silencerCount = 0;
  for (double i = 0; i < passes.length(); i++)
    if (passes[i]->selfSilence.length() > 0 && passes[i]->g > 0) silencerCount++;
  const base::Null<base::Array<base::Null<base::Array<base::Ref<RawLine>>>>> extraSelfLines =
      detailed ? base::Null<base::Array<base::Null<base::Array<base::Ref<RawLine>>>>>(
                     base::Array<base::Null<base::Array<base::Ref<RawLine>>>>::filled(passes.length(), base::none))
               : base::none;
  for (double i = 0; i < passes.length(); i++) {
    const auto p = passes[i];
    if (p->selfSilence.length() == 0 || p->g <= 0) continue;
    hasSelfSilence = true;
    for (const auto& s : p->selfSilence) {
      const double sil = base::max(0, s->seconds - p->busy);
      if (sil <= 0) continue;
      // Self-silencing Programs never mutually subsidise each other (staggering identical self-silencing buffs
      // loses no casts — run-09 h8-3 / h10-7); other active Programs are weighted by cadence overlap and shared
      // across all self-silencers so one spell cannot subsidise multiple self-silencing Programs.
      double others = 0;
      for (double j = 0; j < passes.length(); j++) {
        const auto q = passes[j];
        if (j == i || q->prog->kind == ProgramKind::passive || q->perUse <= 0 || q->selfSilence.length() > 0) continue;
        const double cycle = q->uses > 0 ? 60 / q->uses : 60;
        const double overlap = sil / (sil + cycle);
        others += q->g * q->perUse * overlap;
      }
      others /= base::max(1, silencerCount);
      const double covered = base::min(1, (p->g * sil) / fightSecondsPerMinute);
      const double units = -others * covered * k("selfDrawback");
      if (units == 0) continue;
      extraDrawbackFlat.set(i, extraDrawbackFlat[i] + units);
      if (extraSelfLines != base::none) {
        if (!(*extraSelfLines)[i].has()) extraSelfLines->set(i, base::Array<base::Ref<RawLine>>{});
        (*extraSelfLines)[i]->push(
            base::make<RawLine>({.path = s->path, .block = s->block, .term = "self-inflicted drawback", .units = units, .flat = true}));
      }
    }
  }

  const base::Array<base::Ref<ProgramPrice>> progPrices{};
  const bool recordSnap = summaryOut != base::none;
  const base::Null<base::Array<double>> programCredits =
      recordSnap ? base::Null<base::Array<double>>(base::Array<double>::filled(passes.length(), 0)) : base::none;
  double programTotal = 0;
  double total = augmentCredits;
  const double baseFee = k("programFloor");
  const double drawbackCapK = k("drawbackCap");
  const double creditCostFactor = (k("creditCostMinutes") * k("creditCostShare")) / C;
  const double creditCostCapK = k("creditCostCap");
  const double costDiscountCapK = k("costDiscountCap");
  const double storedChargeFeeK = k("storedChargeFee");
  const double extraSourceFeeK = k("extraSourceFee");
  for (double i = 0; i < passes.length(); i++) {
    const auto p = passes[i];
    const double positive = p->g * p->perUse + p->flat;
    const double heldVal = heldValueOfProg.get(i).orElse(0);
    const double capBase = base::max(0, positive + heldVal);
    const double rawDrawback = -(p->g * p->drawbackPerUse + p->drawbackFlat + extraDrawbackFlat[i]);
    const double drawback = -boundedDiscount(rawDrawback, drawbackCapK * capBase);
    double cost = programRuntimeCost(pc, p);
    const double rawCreditCost = p->prog->cost->credits * p->g * creditCostFactor;
    const double creditCost = boundedDiscount(rawCreditCost, creditCostCapK * capBase);
    const double asked = cost + creditCost;
    cost = boundedDiscount(asked, costDiscountCapK * capBase);
    const double creditPart = asked > 0 ? (cost * creditCost) / asked : 0;
    const double rawUnits = positive + drawback - cost;
    const double bankCredits = p->prog->maxCharges > 1 ? storedChargeFeeK * (p->prog->maxCharges - 1) : 0;
    const double extraSources = p->prog->sources.length() > 1 ? extraSourceFeeK * (p->prog->sources.length() - 1) : 0;
    const double computeFee = p->computePotential > 0 ? C * p->computePotential * base::max(0.5, p->g) : 0;
    const double scaleFee = p->scalePotential > 0 ? C * p->scalePotential * k("scalePotentialFee") : 0;
    const double variableCredits = C * (rawUnits + extraSources) + bankCredits + computeFee + scaleFee;
    const double minVariable = heldVal > 0 ? -0.85 * C * heldVal : 0;
    const double credits = baseFee + base::max(minVariable, variableCredits);
    total += credits;
    if (programCredits != base::none) {
      programCredits->set(i, credits);
      programTotal += credits;
    }
    if (detailed) {
      const base::Array<base::Ref<PriceLine>> out{};
      const double scaleNeg = rawDrawback > 0 ? -drawback / rawDrawback : 0;
      for (const auto& l : p->lines) {
        const double scale = l->units < 0 ? scaleNeg : 1;
        out.push(base::make<PriceLine>(
            {.program = p->prog->id, .path = l->path, .block = l->block, .term = l->term, .credits = C * l->units * (l->flat ? 1 : p->g) * scale}));
      }
      const auto selfExtra = (*extraSelfLines)[i];
      if (selfExtra) {
        for (const auto& l : *selfExtra) {
          out.push(base::make<PriceLine>(
              {.program = p->prog->id, .path = l->path, .block = l->block, .term = l->term, .credits = C * l->units * scaleNeg}));
        }
      }
      if (cost - creditPart > 0)
        out.push(base::make<PriceLine>(
            {.program = p->prog->id, .path = "root.cost", .block = "res.cost", .term = "runtime cost", .credits = -C * (cost - creditPart)}));
      if (creditPart > 0)
        out.push(base::make<PriceLine>(
            {.program = p->prog->id, .path = "root.cost", .block = "res.cost", .term = "Credits per use", .credits = -C * creditPart}));
      if (bankCredits > 0)
        out.push(base::make<PriceLine>(
            {.program = p->prog->id, .path = "root.charges", .block = "act.charges", .term = "stored charges banking", .credits = bankCredits}));
      if (extraSources > 0)
        out.push(base::make<PriceLine>({.program = p->prog->id,
                                        .path = "root.charges",
                                        .block = "act.charges",
                                        .term = "extra recharge source flexibility",
                                        .credits = C * extraSources}));
      if (computeFee > 0)
        out.push(base::make<PriceLine>(
            {.program = p->prog->id, .path = "root", .block = p->prog->nodes[0]->block, .term = "Compute scaling potential", .credits = computeFee}));
      if (scaleFee > 0)
        out.push(base::make<PriceLine>(
            {.program = p->prog->id, .path = "root", .block = p->prog->nodes[0]->block, .term = "Stat scaling potential", .credits = scaleFee}));
      if (baseFee > 0)
        out.push(base::make<PriceLine>(
            {.program = p->prog->id, .path = "root", .block = p->prog->nodes[0]->block, .term = "base Program fee", .credits = baseFee}));
      progPrices.push(base::make<ProgramPrice>({.id = p->prog->id,
                                                .name = p->prog->name,
                                                .retained = i >= programs.length(),
                                                .credits = credits,
                                                .usesPerMinute = p->uses,
                                                .g = p->g,
                                                .lines = out}));
    }
  }

  total += applySynergies(pc, fightStats, passes, progPrices, lines, detailed);

  if (detailed) {
    for (double i = 0; i < progPrices.length(); i++) {
      double sum = 0;
      for (const auto& l : progPrices[i]->lines) sum += l->credits;
      progPrices[i]->credits = base::max(baseFee, sum);
    }
  }
  const double roundedTotal = base::max(0, base::round(total));
  if (cache && recordSnap && programCredits != base::none && cache->baseSnapshot == base::none) {
    const auto snap = base::make<PriceBaseSnapshot>({
        .programs = all,
        .stats = stats,
        .fightStats = fightStats,
        .heldValueOfProg = heldValueOfProg,
        .passes = passes,
        .workPasses = passes.slice(),
        .augmentCredits = augmentCredits,
        .programCredits = *programCredits,
        .programTotal = programTotal,
        .total = roundedTotal,
        .hasSelfSilence = hasSelfSilence,
        .needsActiveSummary = summaryOut->needs,
        .activeCount = summaryOut->count,
        .activeUses = summaryOut->uses,
        .activeG = summaryOut->g,
        .directHitG = summaryOut->directHitG,
    });
    cache->baseSnapshot = snap;
  }
  return base::make<PriceBreakdown>({.total = roundedTotal, .augments = augmentCredits, .programs = progPrices, .lines = lines, .standing = stats});
}

}  // namespace cl::sim
