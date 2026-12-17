// Standing-stat pricing terms, price context, and shared pricing math helpers.
#include "sim/pricing/stats.h"
#include "sim/content/statLimits.h"
#include "sim/programs/runtimeTypes.h"
#include "sim/programs/types.h"

namespace cl::sim {

base::Array<std::string> STAT_TERMS() {
  static thread_local const base::Array<std::string> value = {
      "attack",    "siege",    "attackRange", "projectileSpeed", "lifesteal", "penetration",   "defence",      "chassis",  "resilience",
      "healPower", "mobility", "vision",      "compute",         "resources", "rechargeHaste", "regeneration", "exchange",
  };
  return value;
}

base::Record<double> TIMED_STAT_CAP() {
  static thread_local const base::Record<double> value = {{"weaponPower", 1500}, {"compute", 1500}, {"plating", 750},
                                                          {"firewall", 750},     {"fireRate", 4.5}, {"regen", 150}};
  return value;
}

/** Sorted list of coefficient names marked `"provisional": true` in `pricing`, for balancing tools to inspect. */
base::Array<std::string> provisionalCoefficients(base::Ref<PricingData> pricing) {
  const base::Array<std::string> out;
  for (const auto& name : pricing->coefficients.keys()) {
    if (pricing->coefficients[name]->provisional.orElse(false) == true) out.push(name);
  }
  return out.sort();
}

base::Ref<PriceContext> createPriceContext(base::Ref<Rules> rules, base::Ref<PricingData> pricing, double windowTicks, double teamSize) {
  const base::Record<double> coefficients;
  for (const auto& name : pricing->coefficients.keys()) {
    const double v = pricing->coefficients[name]->value;
    if (v != v || v == base::Infinity || v == -base::Infinity)
      throw base::Error(base::cat("pricing: coefficient \"", name, "\" is not a finite number"));
    coefficients.set(name, v);
  }
  const base::Opt<double> windows = coefficients.get("reactionWindows");
  if (!windows.has()) throw base::Error("pricing: coefficient \"reactionWindows\" is missing");
  const base::Ref<PriceContext> pc = base::make<PriceContext>(
      {.rules = rules, .coefficients = coefficients, .reaction = (*windows * windowTicks) / rules->tickRate, .allies = base::max(0, teamSize - 1)});
  pc->baseTerms = statTerms(pc, standingStats(rules, {}));
  return pc;
}

double coefficient(base::Ref<PriceContext> pc, std::string name) {
  const base::Opt<double> v = pc->coefficients.get(name);
  if (!v.has()) throw base::Error(base::cat("pricing: content/pricing.json has no coefficient \"", name, "\""));
  return *v;
}

bool sameStanding(base::Ref<Standing> a, base::Ref<Standing> b) {
  return (a == b ||
          (a->weaponPower == b->weaponPower && a->fireRate == b->fireRate && a->integrity == b->integrity && a->plating == b->plating &&
           a->firewall == b->firewall && a->moveSpeed == b->moveSpeed && a->compute == b->compute && a->bandwidth == b->bandwidth &&
           a->bandwidthRegen == b->bandwidthRegen && a->energy == b->energy && a->energyRegen == b->energyRegen && a->regen == b->regen &&
           a->attackRange == b->attackRange && a->projectileSpeed == b->projectileSpeed && a->visionRange == b->visionRange &&
           a->radius == b->radius && a->resilience == b->resilience && a->critChance == b->critChance && a->lifesteal == b->lifesteal &&
           a->kineticPen == b->kineticPen && a->techPen == b->techPen && a->healPower == b->healPower && a->rechargeHaste == b->rechargeHaste));
}

/** Stats of the regulation Operative plus the given Augment levels. */
base::Ref<Standing> standingStats(base::Ref<Rules> rules, base::Record<double> augments) {
  const base::Ref<Standing> s = base::make<Standing>({
      .weaponPower = rules->operative->attack->damage,
      .fireRate = rules->operativeAttacksPerSecond,
      .integrity = rules->operative->maxHp,
      .plating = rules->operative->plating,
      .firewall = rules->operative->firewall,
      .moveSpeed = rules->operativeSpeedPerSecond,
      .compute = rules->operativeCompute,
      .bandwidth = rules->bandwidth->max,
      .bandwidthRegen = rules->bandwidth->regen * rules->tickRate,
      .energy = rules->energy->max,
      .energyRegen = rules->energy->regen * rules->tickRate,
      .regen = rules->operative->regen * rules->tickRate,
      .attackRange = rules->operative->attack->range,
      .projectileSpeed = rules->operative->attack->projSpeed * rules->tickRate,
      .visionRange = rules->operative->vision,
      .radius = rules->operative->radius,
      .resilience = 0,
      .critChance = 0,
      .lifesteal = 0,
      .kineticPen = 0,
      .techPen = 0,
      .healPower = 0,
      .rechargeHaste = 0,
  });
  for (const auto& id : rules->augmentIds) {
    const base::Ref<AugmentData> a = rules->augments[id];
    const double level = augments.get(id).orElse(0);
    const double bonus = augmentBonus(rules, a, level);
    const double regen = level * a->regenPerLevel.orElse(0);
    if (a->stat == AugmentStat::attackDamage)
      s->weaponPower += bonus;
    else if (a->stat == AugmentStat::attacksPerSecond)
      s->fireRate += bonus;
    else if (a->stat == AugmentStat::attackRange)
      s->attackRange += bonus;
    else if (a->stat == AugmentStat::projectileSpeed)
      s->projectileSpeed += bonus;
    else if (a->stat == AugmentStat::critChance)
      s->critChance += bonus;
    else if (a->stat == AugmentStat::lifesteal)
      s->lifesteal += bonus;
    else if (a->stat == AugmentStat::kineticPen)
      s->kineticPen += bonus;
    else if (a->stat == AugmentStat::techPen)
      s->techPen += bonus;
    else if (a->stat == AugmentStat::healPower)
      s->healPower += bonus;
    else if (a->stat == AugmentStat::rechargeHaste)
      s->rechargeHaste += bonus;
    else if (a->stat == AugmentStat::integrity)
      s->integrity += bonus;
    else if (a->stat == AugmentStat::regen)
      s->regen += bonus;
    else if (a->stat == AugmentStat::plating)
      s->plating += bonus;
    else if (a->stat == AugmentStat::firewall)
      s->firewall += bonus;
    else if (a->stat == AugmentStat::radius) {
      s->radius += bonus;
      s->integrity += fullSteps(a, level, bonus) * a->integrityPerLevel.orElse(0);
    } else if (a->stat == AugmentStat::resilience)
      s->resilience += bonus;
    else if (a->stat == AugmentStat::moveSpeed)
      s->moveSpeed += bonus;
    else if (a->stat == AugmentStat::visionRange)
      s->visionRange += bonus;
    else if (a->stat == AugmentStat::compute)
      s->compute += bonus;
    else if (a->stat == AugmentStat::bandwidth) {
      s->bandwidth += bonus;
      s->bandwidthRegen += regen;
    } else if (a->stat == AugmentStat::bandwidthRegen)
      s->bandwidthRegen += bonus;
    else if (a->stat == AugmentStat::energy) {
      s->energy += bonus;
      s->energyRegen += regen;
    } else if (a->stat == AugmentStat::energyRegen)
      s->energyRegen += bonus;
  }
  return s;
}

void addStat(base::Ref<Standing> s, std::string stat, double amount) {
  if (stat == "weaponPower")
    s->weaponPower = base::max(0, s->weaponPower + amount);
  else if (stat == "fireRate")
    s->fireRate = base::max(0.1, s->fireRate + amount);
  else if (stat == "plating")
    s->plating += amount;
  else if (stat == "firewall")
    s->firewall += amount;
  else if (stat == "compute")
    s->compute = base::max(0, s->compute + amount);
  else if (stat == "regen")
    s->regen = base::max(0, s->regen + amount);
  else if (stat == "moveSpeedPct")
    s->moveSpeed *= 1 + base::max(-0.9, amount);
}

double statOf(base::Ref<Standing> s, std::string stat) {
  if (stat == "weaponPower") return s->weaponPower;
  if (stat == "fireRate") return s->fireRate;
  if (stat == "plating") return s->plating;
  if (stat == "firewall") return s->firewall;
  if (stat == "compute") return s->compute;
  if (stat == "regen") return s->regen;
  return 0;
}

double statValueAt(base::Ref<PriceContext> pc, base::Ref<Standing> base_, std::string stat, double delta, base::Opt<StatValueAtPart> part) {
  const base::Ref<Standing> more = base::make<Standing>(*base_);
  addStat(more, stat, delta);
  const base::Ref<StatTerms> after = statTerms(pc, more);
  const base::Ref<StatTerms> before = statTerms(pc, base_);
  const double siege = after->siege - before->siege;
  if (part.has() && *part == StatValueAtPart::siege) return siege;
  const double all = sumTerms(after) - sumTerms(before);
  return part.has() && *part == StatValueAtPart::fight ? all - siege : all;
}

double gOf(double uses, double maxCharges, double F, double fightShare) {
  return base::min(uses, F * maxCharges) + fightShare * uses;
}

/** Value of a set of standing stats in value units per minute, term by term. */
base::Ref<StatTerms> statTerms(base::Ref<PriceContext> pc, base::Ref<Standing> s) {
  const auto k = [&](std::string name) {
    return coefficient(pc, name);
  };
  const double base_ = pc->rules->mitigationBase;
  const double regulation = pc->rules->operativeAttacksPerSecond;
  const double rate = regulation + k("fireRateShare") * (s->fireRate - regulation);
  const double perMinute = s->weaponPower * rate * 60;
  const double critMul = 1 + (base::min(100, base::max(0, s->critChance)) / 100) * base::max(0, pc->rules->critMultiplier - 1);
  const double pricedCritMul = 1 + (critMul - 1) * k("critCombatFactor");
  const double kPen = base::min(0.6, base::max(0, s->kineticPen / 100));
  const double attack = (perMinute * pricedCritMul * k("attackOnOperatives") * base_) / (base_ + k("refTargetPlating") * (1 - kPen));
  const double siege = perMinute * (pricedCritMul * k("attackOnDrones") * k("attackDroneValue") + k("attackOnStructures") * k("structureValue"));
  const double baseRange = pc->rules->operative->attack->range;
  const double rangeRel = base::max(-0.5, (s->attackRange - baseRange) / baseRange);
  const double attackRange = (attack + siege) * k("attackRangeShare") * rangeRel * (1 + k("attackRangeCurve") * base::max(0, rangeRel));
  const double baseProj = pc->rules->operative->attack->projSpeed * pc->rules->tickRate;
  const double speedSaved = baseProj > 0 && s->projectileSpeed > 0 ? base::max(0, 1 - baseProj / s->projectileSpeed) : 0;
  const double projectileSpeed = (attack + siege) * (s->attackRange / baseRange) * k("projectileSpeedShare") * speedSaved;
  const double regPlating = pc->rules->operative->plating;
  const double regFirewall = pc->rules->operative->firewall;
  const double pStat = base::max(0, s->plating);
  const double fStat = base::max(0, s->firewall);
  const double defenceStat = k("kineticShare") * pStat + (1 - k("kineticShare")) * fStat;
  const double regDefence = k("kineticShare") * regPlating + (1 - k("kineticShare")) * regFirewall;
  const double armour = (base_ + defenceStat) / (base_ + regDefence);
  const double resFactor = k("resistanceFactor");
  const double effPlating = base::min(pStat, regPlating) + resFactor * base::max(0, pStat - regPlating);
  const double effFirewall = base::min(fStat, regFirewall) + resFactor * base::max(0, fStat - regFirewall);
  const double pricedDefence = k("kineticShare") * effPlating + (1 - k("kineticShare")) * effFirewall;
  const double lsFrac = base::min(0.8, base::max(0, s->lifesteal / 100));
  const double droneLsDmg = perMinute * critMul * k("attackOnDrones") * pc->rules->lifesteal->droneFactor * k("lifestealDroneShare");
  const double lifesteal = lsFrac * pc->rules->lifesteal->basicAttack * (attack + droneLsDmg) * k("healValue") * k("lifestealCombatFactor") * armour;
  const double penetration = base::max(0, s->kineticPen) * k("kineticPenBase") + base::max(0, s->techPen) * k("techPenBase");
  const double ehp = s->integrity * (1 + pricedDefence / base_) * k("ehpUsesPerMinute");
  const double baseRadius = pc->rules->operative->radius;
  const double sizeRel = baseRadius > 0 ? base::max(0, (s->radius - baseRadius) / baseRadius) : 0;
  const double chassis = (k("chassisBodyShare") - k("chassisLiabilityShare")) * sizeRel * ehp;
  const double resFrac = base::min(0.8, base::max(0, s->resilience / 100));
  const double resilience = k("resilienceShare") * resFrac * (1 + k("resilienceCurve") * resFrac) * ehp;
  const double healPower = base::max(0, s->healPower) * k("healPowerBase");
  const double rel = base::max(-0.5, (s->moveSpeed - pc->rules->operativeSpeedPerSecond) / pc->rules->operativeSpeedPerSecond);
  const double mobility = k("moveShare") * rel * (1 + rel) * ehp;
  const double baseVision = pc->rules->operative->vision;
  const double visionExcess = base::max(0, s->visionRange - baseVision);
  const double vision = k("visionPerMetre") * visionExcess * (1 + (k("visionCurve") * visionExcess) / baseVision);
  const double compute = k("computeHolding") * s->compute;
  const double resources = (s->bandwidthRegen * 60 * k("resourceRegenShare") + s->bandwidth * k("poolUsesPerMinute")) * k("bandwidthValue") +
                           (s->energyRegen * 60 * k("resourceRegenShare") + s->energy * k("poolUsesPerMinute")) * k("energyValue");
  const double rechargeHaste = base::max(0, s->rechargeHaste) * k("rechargeHasteBase");
  // Regenerated Integrity takes damage after Plating and Firewall, matching def.heal, def.shield and lifesteal.
  const double regeneration = s->regen * k("regenPerPoint") * armour;
  // The regulation body's attack and effective Integrity: the exchange term prices only what both gained.
  const double attack0 = (pc->rules->operative->attack->damage * regulation * 60 * k("attackOnOperatives") * base_) / (base_ + k("refTargetPlating"));
  const double ehp0 = pc->rules->operative->maxHp * (1 + regDefence / base_) * k("ehpUsesPerMinute");
  const double exchange = attack0 > 0 ? k("exchangeShare") * base::max(0, attack / attack0 - 1) * base::max(0, ehp - ehp0) : 0;
  return base::make<StatTerms>({
      .attack = attack,
      .siege = siege,
      .attackRange = attackRange,
      .projectileSpeed = projectileSpeed,
      .lifesteal = lifesteal,
      .penetration = penetration,
      .defence = ehp,
      .chassis = chassis,
      .resilience = resilience,
      .healPower = healPower,
      .mobility = mobility,
      .vision = vision,
      .compute = compute,
      .resources = resources,
      .rechargeHaste = rechargeHaste,
      .regeneration = regeneration,
      .exchange = exchange,
  });
}

double sumTerms(base::Ref<StatTerms> t) {
  return (t->attack + t->siege + t->attackRange + t->projectileSpeed + t->lifesteal + t->penetration + t->defence + t->chassis + t->resilience +
          t->healPower + t->mobility + t->vision + t->compute + t->resources + t->rechargeHaste + t->regeneration + t->exchange);
}

/** Smooth harmonic minimum `a * b / (a + b)`: strictly increasing in both arguments without a flat cliff. */
double softMin(double a, double b) {
  if (a <= 0 || b <= 0) return 0;
  return (a * b) / (a + b);
}

/** C¹-smooth bounded discount: exact `asked` up to 65% of `cap`, then strictly increasing asymptotically toward `cap`. */
double boundedDiscount(double asked, double cap) {
  if (asked <= 0 || cap <= 0) return 0;
  const double knee = 0.65 * cap;
  if (asked <= knee) return asked;
  const double rem = cap - knee;
  const double over = asked - knee;
  return knee + (rem * over) / (rem + over);
}

double timeSeconds(base::Ref<CompiledProgram> prog) {
  for (const auto& src : prog->sources)
    if (src->block == "rch.time") return src->p["seconds"].asNumber();
  return 0;
}

}  // namespace cl::sim
