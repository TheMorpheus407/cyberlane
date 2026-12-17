// Per-Program pricing pass and per-operation memo cache (`PriceBuildCache`).
#include "sim/pricing/pass.h"

#include "sim/programs/scaling.h"

namespace cl::sim {

static double chargeRate(base::Ref<Pricer> pr, base::Ref<CompiledProgram> prog);
static void computeDaemonUses(base::Fn<double(std::string)> k, base::Ref<Standing> stats, base::Ref<CompiledProgram> prog, double rate, double F,
                              double activeProgCount, double sumActiveUses, double sumActiveG, double sumDirectHitG, base::Ref<ProgramPass> cur);
namespace {
/** Prototype-backed `Pricer` reused across `passBuild` calls to avoid per-call closure allocation churn. */
class ProgramPricer : public Pricer, public base::Self {
 public:
  ProgramPricer();

  base::Ref<PriceContext> pc;
  base::Ref<Standing> standingOnly;
  bool isPass1 = false;
  bool collectLines = true;
  base::Ref<ProgramPass> cur;
  base::Array<base::Ref<CNode>> curNodes;
  base::Null<base::Array<base::Ref<CachedPass1StandingAdds>>> curStandingAdds;
  base::Null<base::Array<base::Ref<CachedPass1TimedAdds>>> curTimedAdds;
  double k(std::string name) override;
  void reset(base::Ref<PriceContext> pc, base::Ref<Standing> stats, base::Ref<Standing> baseStats, base::Ref<Standing> standingOnly, bool isPass1,
             bool collectLines);
  base::Ref<CNode> node(double idx) override;
  double slot(base::Ref<CNode> n, std::string slot, base::Ref<PriceEnv> env) override;
  double amount(base::Ref<Amount> a, base::Ref<CNode> n) override;
  double statValue(std::string stat, double delta, base::Opt<PricerStatValuePart> part) override;
  double timedStatValue(std::string stat, double amount, double uptime, base::Opt<PricerTimedStatValuePart> part) override;
  void timedBuff(std::string stat, double amount, double uptime) override;
  void standing(std::string stat, double amount) override;
  void hits(double count) override;
  void note(base::Ref<CNode> n, std::string term, double value) override;
  void boost(base::Ref<CNode> n, std::string scope, double secs, double fill, double applications, base::Opt<bool> needsTarget) override;
  void rechargeBoost(base::Ref<CNode> n, double pct, double seconds, bool sustained, double weight) override;
  void lifesteal(base::Ref<CNode> n, double pct, base::Array<std::string> sources, double uptime) override;
  void addControl(base::Ref<CNode> /*n*/, base::Ref<PriceEnv> env, double holdSeconds, double lockWeight) override;
  void addUptime(PricerAddUptimeBucket bucket, double amount, base::Ref<PriceEnv> env) override;
  void echo(base::Ref<CNode> n, double pct, double window, double arrives, base::Ref<PriceEnv> env) override;
};
}  // namespace
static base::Ref<ProgramPricer> SHARED_PRICER();

base::Ref<PriceBuildCache> createPriceCache() {
  return base::make<PriceBuildCache>({.recording = true, .pass1 = {}, .pass2 = {}, .activeRate = {}});
}

/** Charges per minute the sources of a Program can deliver at most in play. Never zero for a valid charged Program. */
static double chargeRate(base::Ref<Pricer> pr, base::Ref<CompiledProgram> prog) {
  double others = 0;
  for (const auto& src : prog->sources)
    if (!src->spec->feedback.orElse(false) && src->spec->rate) others += (*src->spec->rate)(pr, src, prog, 0);
  double total = others;
  for (const auto& src : prog->sources)
    if (src->spec->feedback.orElse(false) && src->spec->rate) total += (*src->spec->rate)(pr, src, prog, others);
  return prog->maxCharges > 0 ? base::max(0.05, total) : total;
}

bool usesActiveSummary(base::Ref<CompiledProgram> prog) {
  const auto t = prog->trigger;
  return t != base::none &&
         (t->block == "trg.on_cast" || t->block == "trg.on_program_hit" || (t->block == "trg.chance" && t->p["on"] == "program_hit"));
}

/** Computes a single active Program's contribution to the build-wide active cast/hit summary. */
base::Ref<ComputeActiveRateResult> computeActiveRate(base::Ref<PriceContext> pc, base::Ref<Standing> stats, base::Ref<Standing> baseStats,
                                                     base::Ref<CompiledProgram> p) {
  const auto k = [&](std::string name) {
    return coefficient(pc, name);
  };
  const auto minCycle = k("minCycleSeconds");
  const auto fightShare = k("fightShare");
  const auto F = k("fightsPerMinute");
  const auto r = p->nodes[0];
  const auto pBusy = p->castSeconds + (p->kind == ProgramKind::channel ? r->p["seconds"].asNumber() : 0);
  double pRate = 0;
  if (p->maxCharges > 0) {
    const auto prRate = base::create<ProgramPricer>();
    prRate->rules = pc->rules;
    prRate->pc = pc;
    prRate->stats = stats;
    prRate->baseStats = baseStats;
    prRate->reaction = pc->reaction;
    prRate->foes = pc->allies + 1;
    pRate = chargeRate(prRate, p);
  }
  const auto pUses = base::min(pRate, 60 / (pBusy + minCycle));
  const auto pG = gOf(pUses, p->maxCharges, F, fightShare);
  const auto stages = 1 + (p->recast ? p->recast->kids["stages"].length() : 0);
  const auto uses = pUses * stages;
  const auto g = pG * stages;
  const auto directHit = p->nodes.some([&](base::Ref<CNode> nd) { return nd->spec->countsAsHit.orElse(false); });
  return base::make<ComputeActiveRateResult>({.uses = uses, .g = g, .directHit = directHit});
}

static void computeDaemonUses(base::Fn<double(std::string)> k, base::Ref<Standing> stats, base::Ref<CompiledProgram> prog, double rate, double F,
                              double activeProgCount, double sumActiveUses, double sumActiveG, double sumDirectHitG, base::Ref<ProgramPass> cur) {
  const auto trig = prog->trigger;
  if (trig == base::none) return;
  if (trig->block == "trg.on_attack_hit") {
    const auto rawFires = (stats->fireRate * 60) / trig->p["every"].asNumber();
    if (prog->maxCharges > 0) {
      const auto fires = softMin(rawFires, rate);
      cur->uses = fires;
      cur->g = softMin(rawFires * k("attackOnOperatives"), gOf(fires, prog->maxCharges, F, k("fightShare")));
      cur->g1 = softMin(rawFires * k("attackOnOperatives"), gOf(fires, 1, F, k("fightShare")));
    } else {
      cur->uses = rawFires;
      cur->g = rawFires * k("attackOnOperatives");
      cur->g1 = cur->g;
    }
  } else if (trig->block == "trg.on_damage_taken") {
    const auto sources = base::fromJson<base::Array<std::string>>(trig->p["sources"]);
    const auto opFires = (sources.indexOf("basicAttack") >= 0 ? k("incomingAttacksPerMinute") : 0) +
                         (sources.indexOf("program") >= 0 ? k("incomingProgramsPerMinute") : 0) +
                         (sources.indexOf("daemon") >= 0 ? k("incomingProgramsPerMinute") * 0.5 : 0);
    const auto waveFires = (sources.indexOf("drone") >= 0 ? k("incomingWaveHitsPerMinute") : 0) +
                           (sources.indexOf("neutral") >= 0 ? k("incomingWaveHitsPerMinute") * 0.3 : 0);
    const auto raw = opFires + waveFires;
    const auto fires = prog->maxCharges > 0 ? softMin(raw, rate) : raw;
    cur->uses = fires;
    cur->g = opFires > 0 ? base::min(opFires, fires) : fires;
  } else if (trig->block == "trg.on_kill") {
    const auto on = trig->p["on"].asString();
    double raw = 0;
    if (on == "kill")
      raw = k("max.takedown") * k("avail.lastHit.enemyOperative");
    else if (on == "takedown")
      raw = k("max.takedown") * k("avail.takedown");
    else {
      const auto aff = base::fromJson<base::Array<std::string>>(trig->p["affects"]);
      if (aff.indexOf("drone") >= 0) raw += 12.7 * k("avail.lastHit.enemyDrone");
      if (aff.indexOf("neutral") >= 0) raw += k("max.lastHit.neutral") * k("avail.lastHit.neutral");
      if (aff.indexOf("operative") >= 0) raw += k("max.takedown") * k("avail.lastHit.enemyOperative");
    }
    const auto fires = prog->maxCharges > 0 ? softMin(raw, rate) : raw;
    cur->uses = fires;
    cur->g = on == "last_hit" ? gOf(fires, base::max(1, prog->maxCharges), F, k("fightShare")) : fires;
  } else if (trig->block == "trg.on_death") {
    const auto raw = k("deathsPerMinute");
    const auto fires = prog->maxCharges > 0 ? softMin(raw, rate) : raw;
    cur->uses = fires;
    cur->g = fires;
  } else if (trig->block == "trg.on_cast") {
    const auto every = trig->p["every"].asNumber();
    const auto baseCasts = k("refCastsPerMinute") + activeProgCount * k("onCastPerProgram");
    const auto rawUses = base::max(baseCasts, sumActiveUses) / every;
    const auto rawG = base::max(baseCasts, sumActiveG) / every;
    if (prog->maxCharges > 0) {
      cur->uses = softMin(rawUses, rate);
      cur->g = base::min(rawG, gOf(cur->uses, prog->maxCharges, F, k("fightShare")));
    } else {
      cur->uses = rawUses;
      cur->g = rawG;
    }
  } else if (trig->block == "trg.on_program_hit") {
    const auto baseHits = k("max.programHit.enemyOperative") + activeProgCount * k("onProgHitPerProgram");
    const auto raw = base::max(baseHits, sumDirectHitG) / trig->p["every"].asNumber();
    const auto fires = prog->maxCharges > 0 ? softMin(raw, rate) : raw;
    cur->uses = fires;
    cur->g = fires;
  } else if (trig->block == "trg.low_health") {
    const auto raw = k("lowHealthTriggersPerMinute") * (trig->p["below"].asNumber() / 0.3);
    const auto fires = prog->maxCharges > 0 ? softMin(raw, rate) : raw;
    cur->uses = fires;
    // What fires at the threshold is never spent early or wasted: every trigger counts for more than one use
    // of the same effect cast by hand.
    cur->g = fires * k("lowHealthWorth");
  } else if (trig->block == "trg.chance") {
    const auto on = trig->p["on"].asString();
    const auto pct = trig->p["pct"].asNumber();
    double raw = 0;
    if (on == "attack")
      raw = stats->fireRate * 60 * pct;
    else if (on == "program_hit") {
      const auto baseHits = k("max.programHit.enemyOperative") + activeProgCount * k("onProgHitPerProgram");
      raw = base::max(baseHits, sumDirectHitG) * pct;
    } else
      raw = (k("incomingAttacksPerMinute") + k("incomingProgramsPerMinute")) * pct;
    const auto fires = prog->maxCharges > 0 ? softMin(raw, rate) : raw;
    cur->uses = fires;
    cur->g = on == "attack" ? fires * k("attackOnOperatives") : fires;
  } else {
    double fires = 60 / trig->p["seconds"].asNumber();
    if (prog->maxCharges > 0) fires = softMin(fires, rate);
    cur->uses = fires;
    cur->g = fires * k("periodicUptime");
  }
}

namespace {

ProgramPricer::ProgramPricer() {
  reaction = 0;
  foes = 1;
  g = 0;
  g1 = 0;
  uses = 0;
  isPeriodic = false;
  sustained = false;
  holding = false;
  stacks = 0;
  mul = 1;
  chargedTrigger = false;
}

double ProgramPricer::k(std::string name) {
  return coefficient(this->pc, name);
}

void ProgramPricer::reset(base::Ref<PriceContext> pc, base::Ref<Standing> stats, base::Ref<Standing> baseStats, base::Ref<Standing> standingOnly,
                          bool isPass1, bool collectLines) {
  this->pc = pc;
  this->rules = pc->rules;
  this->stats = stats;
  this->baseStats = baseStats;
  this->standingOnly = standingOnly;
  this->reaction = pc->reaction;
  this->foes = pc->allies + 1;
  this->isPass1 = isPass1;
  this->collectLines = collectLines;
}

base::Ref<CNode> ProgramPricer::node(double idx) {
  return this->curNodes[idx];
}

double ProgramPricer::slot(base::Ref<CNode> n, std::string slot, base::Ref<PriceEnv> env) {
  const auto kids = n->kids.get(slot);
  if (!kids) return 0;
  const auto cur = this->cur;
  const auto nodes = this->curNodes;
  const auto collectLines = this->collectLines;
  double total = 0;
  for (double i = 0; i < kids->length(); i++) {
    const auto c = nodes[(*kids)[i]];
    const auto spec = c->spec;
    if (spec->price) {
      const auto sub = (*spec->price)(base::self(this), c, env);
      if (this->sustained && sub != 0) {
        cur->flat += sub;
        if (collectLines)
          cur->lines.push(base::make<RawLine>({.path = c->path, .block = c->block, .term = "value (always on)", .units = sub, .flat = true}));
        continue;
      }
      total += sub;
      continue;
    }
    if (!spec->value || spec->category == Category::hit || spec->category == Category::cost || spec->category == Category::source) continue;
    const auto raw = (*spec->value)(base::self(this), c, env);
    const auto flat = this->sustained;
    const auto effW = env->w > 0 ? env->w : spec->category == Category::action ? env->fire : 0;
    const auto onHitCc =
        !env->self && (spec->hold.has() || spec->axis == "cc") && cur->prog->trigger != base::none &&
        (cur->prog->trigger->block == "trg.on_attack_hit" || (cur->prog->trigger->block == "trg.chance" && cur->prog->trigger->p["on"] == "attack"));
    const auto ccMul = onHitCc ? coefficient(this->pc, "onHitControlPremium") : 1;
    double v = raw * effW * ccMul;
    std::string term = "value";
    if (spec->hostile.orElse(false) && env->self) {
      double share = coefficient(this->pc, "selfDrawback");
      const auto secs = c->p.has("seconds") && c->p["seconds"].isNumber() ? c->p["seconds"].asNumber() : 0;
      if (spec->hold && secs > 0) share *= base::max(0, secs - cur->busy) / secs;
      if (spec->id == "vis.reveal") share *= coefficient(this->pc, "selfRevealShare");
      if (spec->silences) {
        if (!flat) cur->selfSilence.push(base::make<ProgramPassSelfSilence>({.path = c->path, .block = c->block, .seconds = (*spec->silences)(c)}));
        share = 0;
      }
      v = -v * share;
      term = "self-inflicted drawback";
      if (flat)
        cur->drawbackFlat += v;
      else
        cur->drawbackPerUse += v;
    } else {
      if (flat)
        cur->flat += v;
      else
        total += v;
      if (!flat) {
        if (spec->hostile.orElse(false)) {
          const auto loss = raw * (env->wFull - effW) * ccMul;
          if (loss > 0 && env->gate >= 0)
            cur->losses.push(base::make<ProgramPassLosses>(
                {.gate = env->gate, .units = loss, .damage = spec->pve.orElse(false) || spec->countsAsHit.orElse(false)}));
          if (spec->pve.orElse(false) || spec->countsAsHit.orElse(false)) {
            cur->damagePerUse += v;
            if (c->block != "dmg.echo") cur->nonEchoDmgPerUse += v;
          }
        }
        if (spec->lock)
          cur->controls.push(base::make<ProgramPassControls>(
              {.gate = env->gate, .weight = base::min(1, env->n > 0 ? env->n : env->fire) * (*spec->lock)(base::self(this), c, env)}));
        if (spec->hold) cur->holdPerUse += (*spec->hold)(base::self(this), c, env) * effW * ccMul;
      } else {
        if (spec->hold) cur->holdFlat += (*spec->hold)(base::self(this), c, env) * effW * ccMul;
        if (spec->hostile.orElse(false) && (spec->pve.orElse(false) || spec->countsAsHit.orElse(false))) {
          cur->damageFlat += v;
          if (c->block != "dmg.echo") cur->nonEchoDmgFlat += v;
        }
      }
      if (spec->countsAsHit.orElse(false) && !flat) cur->hits += env->n;
      double wave = 0;
      if (spec->pve.orElse(false) && env->pve > 0) {
        wave = raw * env->pve;
        if (flat)
          cur->flat += wave;
        else {
          total += wave;
          cur->wavePerUse += wave;
        }
        if (collectLines)
          cur->lines.push(base::make<RawLine>({.path = c->path,
                                               .block = c->block,
                                               .term = flat ? "on Drones and camps (always on)" : "on Drones and camps",
                                               .units = wave,
                                               .flat = flat}));
      }
      if (spec->hostile.orElse(false) && (spec->pve.orElse(false) || spec->countsAsHit.orElse(false))) {
        const auto dmgUnits = v + wave;
        if (c->block == "dmg.dot") {
          if (flat)
            cur->dotDmgFlat += dmgUnits;
          else
            cur->dotDmgPerUse += dmgUnits;
        } else {
          if (flat)
            cur->directDmgFlat += dmgUnits;
          else
            cur->directDmgPerUse += dmgUnits;
        }
      }
      if (spec->pve.orElse(false) && spec->countsAsHit.orElse(false) && env->siege > 0) {
        const auto siege = raw * env->siege * (flat ? 1 : this->uses);
        cur->flat += siege;
        if (collectLines)
          cur->lines.push(base::make<RawLine>(
              {.path = c->path, .block = c->block, .term = flat ? "on structures (always on)" : "on structures", .units = siege, .flat = true}));
      }
    }
    if (collectLines && v != 0)
      cur->lines.push(
          base::make<RawLine>({.path = c->path, .block = c->block, .term = flat ? term + " (always on)" : term, .units = v, .flat = flat}));
  }
  return total;
}

double ProgramPricer::amount(base::Ref<Amount> a, base::Ref<CNode> n) {
  const auto baseStats = this->baseStats;
  const auto pc = this->pc;
  if (a->compute > 0) this->cur->computePotential += a->compute * coefficient(pc, "computeScaleFloor") * this->mul;
  // Structural rule (Feedback & Scaling): body-stat scaling reads strictly purchased base stats (`baseStats`)
  // and obeys the identical relative scaling cap (`capAmountScaled`) used at runtime.
  double scaled = a->weaponPower * baseStats->weaponPower + a->compute * baseStats->compute + a->maxIntegrity * baseStats->integrity +
                  a->plating * baseStats->plating + a->firewall * baseStats->firewall;
  for (double i = 0; i < BODY_SCALE_STATS().length(); i++) {
    const auto s = BODY_SCALE_STATS()[i];
    if (s->classic) continue;
    const auto coeff = base::field<double>(a, base::str(s->key));
    if (coeff != 0) scaled += coeff * pricingStatValue(baseStats, pc->rules, s->key);
  }
  const auto amtSpec = n ? n->spec->params.get("amount") : base::none;
  const auto amtMax = amtSpec.has() && amtSpec->is<ParamSpecAmount>() ? amtSpec->as<ParamSpecAmount>()->max : 5000;
  const auto v = a->flat + capAmountScaled(a, scaled, amtMax) + a->perStack * this->stacks + a->perMetre * coefficient(pc, "refTravel");
  const auto extraPot = amountScalePotential(a, amtMax);
  if (extraPot > 0) this->cur->scalePotential += extraPot * base::max(0.5, this->mul);
  return v * this->mul;
}

double ProgramPricer::statValue(std::string stat, double delta, base::Opt<PricerStatValuePart> part) {
  return statValueAt(this->pc, this->stats, stat, delta, part.has() ? base::enumFrom<StatValueAtPart>(base::str(*part)) : base::none);
}

double ProgramPricer::timedStatValue(std::string stat, double amount, double uptime, base::Opt<PricerTimedStatValuePart> part) {
  const auto standingOnly = this->standingOnly;
  const auto mLow = statValueAt(this->pc, standingOnly, stat, amount, part.has() ? base::enumFrom<StatValueAtPart>(base::str(*part)) : base::none);
  const auto otherFight = base::make<Standing>(*this->stats);
  const auto own = base::max(0, amount * uptime);
  if (own > 0) {
    const auto floor = statOf(standingOnly, stat);
    const auto curVal = statOf(otherFight, stat);
    const auto target = base::max(floor, curVal - own);
    if (stat == "weaponPower")
      otherFight->weaponPower = target;
    else if (stat == "fireRate")
      otherFight->fireRate = target;
    else if (stat == "plating")
      otherFight->plating = target;
    else if (stat == "firewall")
      otherFight->firewall = target;
    else if (stat == "compute")
      otherFight->compute = target;
    else if (stat == "regen")
      otherFight->regen = target;
  }
  const auto mHigh = statValueAt(this->pc, otherFight, stat, amount, part.has() ? base::enumFrom<StatValueAtPart>(base::str(*part)) : base::none);
  return 0.5 * (mLow + mHigh);
}

void ProgramPricer::timedBuff(std::string stat, double amount, double uptime) {
  if (!this->isPass1 || amount <= 0 || uptime <= 0) return;
  if (this->curTimedAdds != base::none)
    this->curTimedAdds->push(base::make<CachedPass1TimedAdds>({.stat = stat, .amount = amount, .uptime = uptime}));
}

void ProgramPricer::standing(std::string stat, double amount) {
  if (amount > 0) {
    if (this->isPass1 && this->curStandingAdds != base::none)
      this->curStandingAdds->push(base::make<CachedPass1StandingAdds>({.stat = stat, .amount = amount}));
    return;
  }
  if (!this->isPass1 && amount < 0) {
    double loss = 0;
    if (stat == "moveSpeedPct") {
      loss = base::max(0, -statValueAt(this->pc, this->baseStats, "moveSpeedPct", base::max(-0.9, amount)));
    } else {
      const auto avail = base::max(0, statOf(this->baseStats, stat));
      const auto eff = base::min(-amount, avail);
      if (eff > 0) loss = base::max(0, -statValueAt(this->pc, this->baseStats, stat, -eff));
    }
    if (loss > 0) {
      const auto units = -loss * coefficient(this->pc, "selfDrawback");
      this->cur->drawbackFlat += units;
      if (this->collectLines)
        this->cur->lines.push(base::make<RawLine>({.path = "root",
                                                   .block = this->cur->prog->nodes[0]->block,
                                                   .term = "self-inflicted drawback (always on)",
                                                   .units = units,
                                                   .flat = true}));
    }
  }
}

void ProgramPricer::hits(double count) {
  this->cur->hits += count;
}

void ProgramPricer::note(base::Ref<CNode> n, std::string term, double value) {
  if (this->collectLines)
    this->cur->lines.push(base::make<RawLine>({.path = n->path, .block = n->block, .term = term, .units = value, .flat = this->sustained}));
}

void ProgramPricer::boost(base::Ref<CNode> n, std::string scope, double secs, double fill, double applications, base::Opt<bool> needsTarget) {
  this->cur->boosts.push(base::make<ProgramPassBoosts>({.path = n->path,
                                                        .scope = scope,
                                                        .secs = secs,
                                                        .fill = fill,
                                                        .applications = applications,
                                                        .flat = this->sustained,
                                                        .needsTarget = needsTarget.orElse(false)}));
}

void ProgramPricer::rechargeBoost(base::Ref<CNode> n, double pct, double seconds, bool sustained, double weight) {
  this->cur->rechargeBoosts.push(base::make<ProgramPassRechargeBoosts>(
      {.path = n->path, .pct = pct, .seconds = seconds, .sustained = sustained, .held = this->holding, .weight = weight}));
}

void ProgramPricer::lifesteal(base::Ref<CNode> n, double pct, base::Array<std::string> sources, double uptime) {
  this->cur->lifesteals.push(base::make<ProgramPassLifesteals>({.path = n->path, .pct = pct, .sources = sources, .uptime = uptime}));
}

void ProgramPricer::addControl(base::Ref<CNode> /*n*/, base::Ref<PriceEnv> env, double holdSeconds, double lockWeight) {
  if (env->self) return;
  const auto effW = env->w > 0 ? env->w : env->fire;
  if (this->sustained) {
    this->cur->holdFlat += holdSeconds * effW;
  } else {
    this->cur->holdPerUse += holdSeconds * effW;
    if (lockWeight > 0)
      this->cur->controls.push(
          base::make<ProgramPassControls>({.gate = env->gate, .weight = base::min(1, env->n > 0 ? env->n : env->fire) * lockWeight}));
  }
}

void ProgramPricer::addUptime(PricerAddUptimeBucket bucket, double amount, base::Ref<PriceEnv> env) {
  if (amount <= 0) return;
  const auto w = base::min(1, env->w > 0 ? env->w : env->fire);
  if (this->sustained)
    base::setField(this->cur->uptimeFlat, base::str(bucket), base::field<double>(this->cur->uptimeFlat, base::str(bucket)) + amount * w);
  else
    base::setField(this->cur->uptime, base::str(bucket), base::field<double>(this->cur->uptime, base::str(bucket)) + amount * w);
}

void ProgramPricer::echo(base::Ref<CNode> n, double pct, double window, double arrives, base::Ref<PriceEnv> env) {
  if (pct <= 0 || window <= 0) return;
  this->cur->echos.push(base::make<ProgramPassEchos>(
      {.path = n->path, .pct = pct, .window = window, .arrives = arrives, .w = env->w > 0 ? env->w : env->fire, .flat = this->sustained}));
}

}  // namespace

static base::Ref<ProgramPricer> SHARED_PRICER() {
  static thread_local const auto value = base::create<ProgramPricer>();
  return value;
}

base::Array<base::Ref<ProgramPass>> passBuild(base::Ref<PriceContext> pc, base::Ref<Standing> stats, base::Ref<Standing> baseStats,
                                              base::Ref<Standing> standingOnly, base::Array<base::Ref<CompiledProgram>> programs, double retainedFrom,
                                              base::Null<base::Ref<Standing>> collectStanding, base::Null<base::Record<double>> collectTimed,
                                              base::Null<base::Array<double>> heldValueOut, base::Opt<base::Ref<PriceBuildCache>> cache,
                                              bool collectLines, base::Opt<base::Ref<ActiveSummary>> activeSummaryIn,
                                              base::Opt<base::Ref<CachedPass1>> pass1Out, base::Opt<base::Ref<ActiveSummary>> activeSummaryOut) {
  const auto isPass1 = collectStanding != base::none || pass1Out != base::none;
  const auto pr = SHARED_PRICER();
  pr->reset(pc, stats, baseStats, standingOnly, isPass1, collectLines);
  const auto k = [&](std::string name) {
    return pr->k(name);
  };
  const base::Array<base::Ref<ProgramPass>> out;
  const auto F = k("fightsPerMinute");
  bool needsActiveSummary = activeSummaryIn != base::none ? activeSummaryIn->needs : false;
  double activeProgCount = activeSummaryIn != base::none ? activeSummaryIn->count : 0;
  double sumActiveUses = activeSummaryIn != base::none ? activeSummaryIn->uses : 0;
  double sumActiveG = activeSummaryIn != base::none ? activeSummaryIn->g : 0;
  double sumDirectHitG = activeSummaryIn != base::none ? activeSummaryIn->directHitG : 0;
  if (activeSummaryIn == base::none) {
    for (double i = 0; i < programs.length(); i++) {
      if (usesActiveSummary(programs[i])) {
        needsActiveSummary = true;
        break;
      }
    }
    if (needsActiveSummary) {
      const auto minCycle = k("minCycleSeconds");
      const auto fightShare = k("fightShare");
      for (double i = 0; i < programs.length(); i++) {
        const auto p = programs[i];
        if (p->kind == ProgramKind::passive) continue;
        activeProgCount++;
        const auto slot = cache ? cache->activeRate.get(p) : base::none;
        if (slot != base::none && sameStanding(slot->stats, stats)) {
          sumActiveUses += slot->uses;
          sumActiveG += slot->g;
          if (slot->directHit) sumDirectHitG += slot->g;
          continue;
        }
        const auto r = p->nodes[0];
        const auto pBusy = p->castSeconds + (p->kind == ProgramKind::channel ? r->p["seconds"].asNumber() : 0);
        const auto pRate = p->maxCharges > 0 ? chargeRate(pr, p) : 0;
        const auto pUses = base::min(pRate, 60 / (pBusy + minCycle));
        const auto pG = gOf(pUses, p->maxCharges, F, fightShare);
        const auto stages = 1 + (p->recast ? p->recast->kids["stages"].length() : 0);
        const auto uses = pUses * stages;
        const auto g = pG * stages;
        const auto directHit = p->nodes.some([&](base::Ref<CNode> nd) { return nd->spec->countsAsHit.orElse(false); });
        if (cache && cache->recording)
          cache->activeRate.set(p, base::make<CachedRateSlot>({.stats = stats, .uses = uses, .g = g, .directHit = directHit}));
        sumActiveUses += uses;
        sumActiveG += g;
        if (directHit) sumDirectHitG += g;
      }
    }
  }
  if (activeSummaryOut != base::none) {
    activeSummaryOut->needs = needsActiveSummary;
    activeSummaryOut->count = activeProgCount;
    activeSummaryOut->uses = sumActiveUses;
    activeSummaryOut->g = sumActiveG;
    activeSummaryOut->directHitG = sumDirectHitG;
  }
  for (double i = 0; i < programs.length(); i++) {
    const auto prog = programs[i];
    const auto readsActive = needsActiveSummary && usesActiveSummary(prog);
    if (cache && isPass1) {
      const auto slot = cache->pass1.get(prog);
      if (slot != base::none && sameStanding(slot->stats, stats) &&
          (!readsActive || (slot->activeCount == activeProgCount && slot->activeUses == sumActiveUses && slot->activeG == sumActiveG &&
                            slot->directHitG == sumDirectHitG))) {
        const auto hit = slot->val;
        for (double a = 0; a < hit->standingAdds.length(); a++) {
          const auto add = hit->standingAdds[a];
          const auto before = sumTerms(statTerms(pc, *collectStanding));
          addStat(*collectStanding, add->stat, add->amount);
          const auto after = sumTerms(statTerms(pc, *collectStanding));
          if (heldValueOut != base::none) heldValueOut->set(i, (*heldValueOut)[i] + base::max(0, after - before));
        }
        if (collectTimed != base::none) {
          for (double a = 0; a < hit->timedAdds.length(); a++) {
            const auto add = hit->timedAdds[a];
            const auto cap = TIMED_STAT_CAP().get(add->stat).orElse(1000);
            collectTimed->set(add->stat, base::min(cap, collectTimed->get(add->stat).orElse(0) + add->amount * add->uptime));
          }
        }
        continue;
      }
    } else if (cache && !isPass1) {
      const auto slot = cache->pass2.get(prog);
      if (slot != base::none && sameStanding(slot->stats, stats) && sameStanding(slot->baseStats, baseStats) &&
          sameStanding(slot->standingOnly, standingOnly) &&
          (!readsActive || (slot->activeCount == activeProgCount && slot->activeUses == sumActiveUses && slot->activeG == sumActiveG &&
                            slot->directHitG == sumDirectHitG))) {
        out.push(slot->val);
        continue;
      }
    }
    pr->curStandingAdds =
        isPass1 ? base::Null<base::Array<base::Ref<CachedPass1StandingAdds>>>(base::Array<base::Ref<CachedPass1StandingAdds>>{}) : base::none;
    pr->curTimedAdds =
        isPass1 ? base::Null<base::Array<base::Ref<CachedPass1TimedAdds>>>(base::Array<base::Ref<CachedPass1TimedAdds>>{}) : base::none;
    double initScalePotential = 0;
    if (prog->hasScales.orElse(false)) {
      pr->curNodes = base::Array<base::Ref<CNode>>::filled(prog->nodes.length(), {});
      for (double ni = 0; ni < prog->nodes.length(); ni++) {
        const auto nd = prog->nodes[ni];
        if (!nd->scales) {
          pr->curNodes.set(ni, nd);
          continue;
        }
        // Structural rule (Feedback): all numeric parameter scaling reads purchased base stats only.
        pr->curNodes.set(ni, resolveScaledNodeForPricing(nd, baseStats, pc->rules));
        initScalePotential += nodeScalePotential(nd);
      }
    } else {
      pr->curNodes = prog->nodes;
    }
    const auto root = pr->curNodes[0];
    const auto busy = prog->castSeconds + (prog->kind == ProgramKind::channel ? root->p["seconds"].asNumber() : 0);
    const auto cur = base::make<ProgramPass>({
        .prog = prog,
        .retained = i >= retainedFrom,
        .uses = 0,
        .g = 0,
        .g1 = 0,
        .perUse = 0,
        .wavePerUse = 0,
        .flat = 0,
        .drawbackPerUse = 0,
        .drawbackFlat = 0,
        .hits = 0,
        .lines = {},
        .losses = {},
        .controls = {},
        .boosts = {},
        .rechargeBoosts = {},
        .lifesteals = {},
        .echos = {},
        .holdPerUse = 0,
        .holdFlat = 0,
        .damagePerUse = 0,
        .damageFlat = 0,
        .nonEchoDmgPerUse = 0,
        .nonEchoDmgFlat = 0,
        .directDmgPerUse = 0,
        .directDmgFlat = 0,
        .dotDmgPerUse = 0,
        .dotDmgFlat = 0,
        .uptime = base::make<ProgramPassUptime>({.immune = 0, .stealth = 0, .revive = 0, .summon = 0}),
        .uptimeFlat = base::make<ProgramPassUptimeFlat>({.immune = 0, .stealth = 0, .revive = 0, .summon = 0}),
        .selfSilence = {},
        .busy = busy,
        .computePotential = 0,
        .scalePotential = initScalePotential,
    });
    pr->cur = cur;
    const auto rate = prog->maxCharges > 0 ? chargeRate(pr, prog) : 0;
    if (prog->kind == ProgramKind::passive) {
      computeDaemonUses(k, stats, prog, rate, F, activeProgCount, sumActiveUses, sumActiveG, sumDirectHitG, cur);
      pr->g1 = base::truthyOr(cur->g1, cur->g);
    } else {
      cur->uses = base::min(rate, 60 / (busy + k("minCycleSeconds")));
      cur->g = gOf(cur->uses, prog->maxCharges, F, k("fightShare"));
      cur->g1 = gOf(cur->uses, 1, F, k("fightShare"));
      pr->g1 = cur->g1;
    }
    pr->g = cur->g;
    pr->uses = cur->uses;
    pr->isPeriodic = prog->kind == ProgramKind::passive && prog->trigger != base::none && prog->trigger->block == "trg.periodic";
    pr->sustained = false;
    pr->holding = false;
    pr->stacks = 0;
    pr->mul = 1;
    pr->chargedTrigger = prog->kind == ProgramKind::passive && prog->maxCharges > 0;
    const auto siege = k("structureValue") * pc->rules->programs->structureDamageFactor * k("siegeUseShare");
    const auto env = base::make<PriceEnv>({
        .w = 1,
        .wFull = 1,
        .rel = 1,
        .gate = -1,
        .self = false,
        .every = 0,
        .cast = 0,
        .n = 1,
        .units = 1,
        .pve = k("droneValue"),
        .siege = siege,
        .fire = 1,
        .condScale = 1,
        .condKeys = {},
        .maxRange = base::Infinity,
    });
    cur->perUse = root->spec->price ? (*root->spec->price)(pr, root, env) : 0;
    if (isPass1) {
      const auto sAdds = *pr->curStandingAdds;
      const auto tAdds = *pr->curTimedAdds;
      if (pass1Out != base::none) {
        pass1Out->standingAdds = sAdds;
        pass1Out->timedAdds = tAdds;
      }
      if (collectStanding != base::none) {
        for (double a = 0; a < sAdds.length(); a++) {
          const auto add = sAdds[a];
          const auto before = sumTerms(statTerms(pc, *collectStanding));
          addStat(*collectStanding, add->stat, add->amount);
          const auto after = sumTerms(statTerms(pc, *collectStanding));
          if (heldValueOut != base::none) heldValueOut->set(i, (*heldValueOut)[i] + base::max(0, after - before));
        }
      }
      if (collectTimed != base::none) {
        for (double a = 0; a < tAdds.length(); a++) {
          const auto add = tAdds[a];
          const auto cap = TIMED_STAT_CAP().get(add->stat).orElse(1000);
          collectTimed->set(add->stat, base::min(cap, collectTimed->get(add->stat).orElse(0) + add->amount * add->uptime));
        }
      }
      if (cache && cache->recording) {
        cache->pass1.set(prog, base::make<CachedPass1Slot>({
                                   .stats = stats,
                                   .activeCount = activeProgCount,
                                   .activeUses = sumActiveUses,
                                   .activeG = sumActiveG,
                                   .directHitG = sumDirectHitG,
                                   .val = base::make<CachedPass1>({.standingAdds = sAdds, .timedAdds = tAdds}),
                               }));
      }
    } else {
      if (cache && cache->recording) {
        cache->pass2.set(prog, base::make<CachedPass2Slot>({
                                   .stats = stats,
                                   .baseStats = baseStats,
                                   .standingOnly = standingOnly,
                                   .activeCount = activeProgCount,
                                   .activeUses = sumActiveUses,
                                   .activeG = sumActiveG,
                                   .directHitG = sumDirectHitG,
                                   .val = cur,
                               }));
      }
      out.push(cur);
    }
  }
  return out;
}

}  // namespace cl::sim
