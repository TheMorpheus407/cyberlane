// Cross-build pricing synergies: recharge boosts, control chains, burst, convex uptime surcharges, echo, on-hit, and lifesteal.
#include "sim/pricing/synergy.h"
#include "sim/programs/charges.h"

namespace cl::sim {

static base::Cell<double> scratchCap();
static base::Cell<base::Float64Array> scratchEffUses();
static base::Cell<base::Float64Array> scratchEffG();
static base::Cell<base::Float64Array> scratchRawAdded();
static base::Cell<base::Float64Array> scratchDeltaG();
static base::Cell<base::Float64Array> scratchLandedBack();
static void ensureScratch(double n);

static base::Cell<double> scratchCap() {
  static thread_local const base::Cell<double> value(0);
  return value;
}

static base::Cell<base::Float64Array> scratchEffUses() {
  static thread_local const base::Cell<base::Float64Array> value(base::Float64Array(0));
  return value;
}

static base::Cell<base::Float64Array> scratchEffG() {
  static thread_local const base::Cell<base::Float64Array> value(base::Float64Array(0));
  return value;
}

static base::Cell<base::Float64Array> scratchRawAdded() {
  static thread_local const base::Cell<base::Float64Array> value(base::Float64Array(0));
  return value;
}

static base::Cell<base::Float64Array> scratchDeltaG() {
  static thread_local const base::Cell<base::Float64Array> value(base::Float64Array(0));
  return value;
}

static base::Cell<base::Float64Array> scratchLandedBack() {
  static thread_local const base::Cell<base::Float64Array> value(base::Float64Array(0));
  return value;
}

static void ensureScratch(double n) {
  if (n <= scratchCap().get()) return;
  scratchCap().set(base::max(32, n * 2));
  scratchEffUses().set(base::Float64Array(scratchCap().get()));
  scratchEffG().set(base::Float64Array(scratchCap().get()));
  scratchRawAdded().set(base::Float64Array(scratchCap().get()));
  scratchDeltaG().set(base::Float64Array(scratchCap().get()));
  scratchLandedBack().set(base::Float64Array(scratchCap().get()));
}

namespace {

struct ApplySynergiesContribs {
  double booster;
  double target;
  std::string path;
  std::string block;
  std::string term;
  double share;
  double addedUses;
};
CL_FIELDS(ApplySynergiesContribs, booster, target, path, block, term, share, addedUses);

CL_ENUM(AddSurchargeBucket, immune, stealth, revive, summon);

}  // namespace

double applySynergies(base::Ref<PriceContext> pc, base::Ref<Standing> fightStats, base::Array<base::Ref<ProgramPass>> passes,
                      base::Array<base::Ref<ProgramPrice>> progPrices, base::Array<base::Ref<PriceLine>> lines, bool detailed) {
  const auto k = [&](std::string name) {
    return coefficient(pc, name);
  };
  const auto C = k("creditsPerValue");
  const auto F = k("fightsPerMinute");
  const auto fightSecondsPerMinute = 60 * k("fightShare");
  const auto nPass = passes.length();
  double total = 0;

  ensureScratch(nPass);
  const auto effUses = scratchEffUses().get();
  const auto effG = scratchEffG().get();
  bool hasBoosts = fightStats->rechargeHaste > 0;
  bool hasLosses = false;
  bool hasControls = false;
  bool hasEchos = false;
  bool hasOnHitDaemon = false;
  bool hasLifesteal = fightStats->lifesteal > 0;
  for (double i = 0; i < nPass; i++) {
    const auto p = passes[i];
    effUses.set(i, p->uses);
    effG.set(i, p->g);
    if (p->boosts.length() > 0 || p->rechargeBoosts.length() > 0) hasBoosts = true;
    if (p->losses.length() > 0) hasLosses = true;
    if (p->controls.length() > 0) hasControls = true;
    if (p->echos.length() > 0) hasEchos = true;
    if (p->prog->trigger != base::none && p->prog->trigger->block == "trg.on_attack_hit" && p->perUse > 0) hasOnHitDaemon = true;
    if (p->lifesteals.length() > 0) hasLifesteal = true;
  }

  // Recharge boosts FIRST: compute full added uses & g delta so boosted Programs also pay full downstream surcharges.
  if (hasBoosts) {
    const auto rawAdded = scratchRawAdded().get();
    for (double i = 0; i < nPass; i++) rawAdded.set(i, 0);
    const base::Array<base::Ref<ApplySynergiesContribs>> contribs{};
    const auto minCycleK = k("minCycleSeconds");
    const auto cdResetShareK = k("cdResetShare");
    const auto boostShareK = k("boostShare");
    const auto fightShareK = k("fightShare");
    const auto periodicUptimeK = k("periodicUptime");
    for (double i = 0; i < nPass; i++) {
      const auto p = passes[i];
      if (p->boosts.length() == 0 && p->rechargeBoosts.length() == 0) continue;
      const auto isPeriodic = p->prog->kind == ProgramKind::passive && p->prog->trigger != base::none && p->prog->trigger->block == "trg.periodic";
      for (double bi = 0; bi < p->boosts.length(); bi++) {
        const auto b = p->boosts[bi];
        const auto rateBase = b->flat ? 1 : !b->needsTarget && (isPeriodic || p->prog->kind != ProgramKind::passive) ? p->uses : p->g;
        const auto perMinute = b->applications * rateBase;
        for (double j = 0; j < nPass; j++) {
          const auto q = passes[j];
          if (q->prog->maxCharges == 0 || q->perUse <= 0) continue;
          if (!(b->scope == "all" || (b->scope == "self" ? i == j : i != j))) continue;
          if (b->scope == "reset" && q->prog->nodes.some([&](base::Ref<CNode> nd) { return nd->block == "cd.reset"; })) continue;
          if (b->scope != "reset" && i != j && programHasCooldownAccel(q->prog)) continue;
          const auto t = timeSeconds(q->prog);
          const auto fill = b->fill + (b->secs > 0 && t > 0 ? b->secs / t : 0);
          if (fill <= 0) continue;
          const auto maxCycle = 60 / (q->busy + minCycleK);
          double added = 0;
          if (i == j) {
            const auto frac = base::min(0.95, fill * b->applications);
            added = base::min(base::max(0, maxCycle - q->uses), (q->uses * frac) / base::max(0.05, 1 - frac));
          } else {
            added = base::min(base::max(0, maxCycle - q->uses), perMinute * fill);
          }
          if (added <= 0) continue;
          rawAdded.set(j, rawAdded[j] + added);
          contribs.push(base::make<ApplySynergiesContribs>({
              .booster = i,
              .target = j,
              .path = b->path,
              .block = b->scope == "reset" ? "cd.reset" : "cd.reduce",
              .term = "recharge boost: extra uses of the Programs it reaches",
              .share = b->scope == "reset" ? cdResetShareK : boostShareK,
              .addedUses = added,
          }));
        }
      }
      for (double ri = 0; ri < p->rechargeBoosts.length(); ri++) {
        const base::Ref<ProgramPassRechargeBoosts> rb = p->rechargeBoosts[ri];
        // Active and periodic self recharge-boosts fire on cooldown (uses/min), not only during fight windows.
        const double rateBase = isPeriodic || p->prog->kind != ProgramKind::passive ? p->uses : p->g;
        const double uptime = rb->sustained ? rb->weight : base::min(1, (rb->seconds * rateBase * rb->weight) / 60);
        for (double j = 0; j < nPass; j++) {
          const base::Ref<ProgramPass> q = passes[j];
          // As in play (programs/charges.ts): a boost held without end reaches accelerators too, others do not.
          if (q->prog->maxCharges == 0 || q->perUse <= 0 || (!rb->held && programHasCooldownAccel(q->prog))) continue;
          const double maxCycle = 60 / (q->busy + minCycleK);
          const double added = base::min(base::max(0, maxCycle - q->uses), q->uses * rb->pct * uptime);
          if (added <= 0) continue;
          rawAdded.set(j, rawAdded[j] + added);
          contribs.push(base::make<ApplySynergiesContribs>({
              .booster = i,
              .target = j,
              .path = rb->path,
              .block = "st.boost",
              .term = "recharge speed boost: faster recharge of build Programs",
              .share = boostShareK,
              .addedUses = added,
          }));
        }
      }
    }
    // Body-stat recharge haste: speeds every charged Program's recharge sources by fightStats.rechargeHaste %.
    const auto bodyHaste = base::max(0, fightStats->rechargeHaste / 100);
    if (bodyHaste > 0) {
      const auto rhShare = k("rechargeHasteSynergy");
      for (double j = 0; j < nPass; j++) {
        const auto q = passes[j];
        if (q->prog->maxCharges == 0 || q->perUse <= 0) continue;
        const auto maxCycle = 60 / (q->busy + minCycleK);
        const auto added = base::min(base::max(0, maxCycle - q->uses), q->uses * bodyHaste);
        if (added <= 0) continue;
        rawAdded.set(j, rawAdded[j] + added);
        contribs.push(base::make<ApplySynergiesContribs>({
            .booster = -1,
            .target = j,
            .path = "",
            .block = "",
            .term = "recharge haste synergy: faster recharge of build Programs",
            .share = rhShare,
            .addedUses = added,
        }));
      }
    }
    const auto deltaG = scratchDeltaG().get();
    for (double j = 0; j < nPass; j++) deltaG.set(j, 0);
    const auto healShareK = k("healUseShare");
    const auto shieldShareK = k("shieldUseShare");
    for (double j = 0; j < nPass; j++) {
      if (rawAdded[j] <= 0) continue;
      const auto q = passes[j];
      const auto maxCycle = 60 / (q->busy + minCycleK);
      const auto nextUses = base::min(maxCycle, q->uses + rawAdded[j]);
      const auto qPeriodic = q->prog->kind == ProgramKind::passive && q->prog->trigger != base::none && q->prog->trigger->block == "trg.periodic";
      const auto nextG = qPeriodic ? nextUses * periodicUptimeK : gOf(nextUses, q->prog->maxCharges, F, fightShareK);
      effUses.set(j, base::max(q->uses, nextUses));
      effG.set(j, base::max(q->g, nextG));
      double dG = base::max(0, effG[j] - q->g);
      // Heals and shields scale with total lane uses (healUseShare / shieldUseShare) beyond fight-only g(U).
      const auto useGain = base::max(0, effUses[j] - q->uses);
      if (useGain > 0 && q->uses > 0) {
        double laneShare = 0;
        for (double ni = 0; ni < q->prog->nodes.length(); ni++) {
          const auto blk = q->prog->nodes[ni]->block;
          if (blk == "def.heal" && healShareK > laneShare)
            laneShare = healShareK;
          else if (blk == "def.shield" && shieldShareK > laneShare)
            laneShare = shieldShareK;
        }
        if (laneShare > 0) {
          const auto curLane = base::max(q->g, q->uses * laneShare);
          const auto nextLane = base::max(effG[j], effUses[j] * laneShare);
          const auto laneDelta = (nextLane - curLane) * (q->g / base::max(1e-9, curLane));
          if (laneDelta > dG) dG = laneDelta;
        }
      }
      deltaG.set(j, dG);
    }
    for (double ci = 0; ci < contribs.length(); ci++) {
      const auto c = contribs[ci];
      const auto denom = rawAdded[c->target];
      if (denom <= 0 || deltaG[c->target] <= 0) continue;
      const auto q = passes[c->target];
      double weightedGain = deltaG[c->target] * c->share;
      // In g(U), faster base recharge replaces boosted opening charges one for one.
      // Price those at most once. Only extra cadence earns the boost premium.
      if (c->share > 1 && !(q->prog->trigger && q->prog->trigger->block == "trg.periodic")) {
        const auto openingGain = base::max(0, base::min(effUses[c->target], F * q->prog->maxCharges) - q->uses);
        weightedGain -= (c->share - 1) * base::min(openingGain, deltaG[c->target]);
      }
      const auto extraG = (weightedGain * c->addedUses) / denom;
      const auto credits = C * extraG * q->perUse;
      if (credits > 0) {
        total += credits;
        if (detailed) {
          const auto line = base::make<PriceLine>({
              .program = c->booster >= 0 ? passes[c->booster]->prog->id : "",
              .path = c->path,
              .block = c->block,
              .term = c->term,
              .credits = credits,
          });
          if (c->booster >= 0) progPrices[c->booster]->lines.push(line);
          lines.push(line);
        }
      }
    }
  }

  // Dodgeable deliveries made to land by the build's own control.
  const auto landedBack = scratchLandedBack().get();
  for (double i = 0; i < nPass; i++) landedBack.set(i, 0);
  if (hasLosses && hasControls) {
    const auto controlSynergyK = k("controlSynergy");
    double totalLockUses = 0;
    for (double j = 0; j < nPass; j++) {
      const auto ctrls = passes[j]->controls;
      if (ctrls.length() == 0) continue;
      double wSum = 0;
      for (double ci = 0; ci < ctrls.length(); ci++) wSum += ctrls[ci]->weight;
      totalLockUses += effG[j] * wSum;
    }
    for (double i = 0; i < nPass; i++) {
      const auto p = passes[i];
      if (effG[i] <= 0 || p->losses.length() == 0) continue;
      // Fast single-gate path (common case: all losses share one delivery gate).
      const auto losses = p->losses;
      const auto firstGate = losses[0]->gate;
      bool singleGate = true;
      for (double li = 1; li < losses.length(); li++) {
        if (losses[li]->gate != firstGate) {
          singleGate = false;
          break;
        }
      }
      const auto applyGate = [&](double gate, double gateUnits, double gateDmgUnits) {
        double lockUses = totalLockUses;
        if (p->controls.length() > 0 && p->prog->nodes[gate]->block != "wld.zone") {
          for (double ci = 0; ci < p->controls.length(); ci++) {
            if (p->controls[ci]->gate == gate) lockUses -= effG[i] * p->controls[ci]->weight;
          }
        }
        if (lockUses <= 0) return;
        const auto coverage = base::min(1, lockUses / effG[i]);
        landedBack.set(i, landedBack[i] + gateDmgUnits * effG[i] * coverage * controlSynergyK);
        const auto credits = C * gateUnits * effG[i] * coverage * controlSynergyK;
        if (credits > 0) {
          total += credits;
          if (detailed) {
            const auto node = p->prog->nodes[gate];
            const auto line = base::make<PriceLine>({.program = p->prog->id,
                                                     .path = node->path,
                                                     .block = node->block,
                                                     .term = "control synergy: dodgeable delivery made to land",
                                                     .credits = credits});
            progPrices[i]->lines.push(line);
            lines.push(line);
          }
        }
      };
      if (singleGate) {
        double u = 0;
        double d = 0;
        for (double li = 0; li < losses.length(); li++) {
          u += losses[li]->units;
          if (losses[li]->damage) d += losses[li]->units;
        }
        applyGate(firstGate, u, d);
      } else {
        const base::Record<double, double> byGate{};
        const base::Record<double, double> damageByGate{};
        for (double li = 0; li < losses.length(); li++) {
          const auto l = losses[li];
          byGate.set(l->gate, (byGate.get(l->gate).orElse(0)) + l->units);
          if (l->damage) damageByGate.set(l->gate, (damageByGate.get(l->gate).orElse(0)) + l->units);
        }
        for (const auto& gateKey : byGate.keys()) {
          const auto gate = gateKey;
          applyGate(gate, byGate[gate], damageByGate.get(gate).orElse(0));
        }
      }
    }
  }

  // Control guarantees and control chains.
  {
    double damagePerMinute = 0;
    double heldPerMinute = 0;
    for (double i = 0; i < nPass; i++) {
      const auto p = passes[i];
      damagePerMinute += effG[i] * p->damagePerUse + p->damageFlat + landedBack[i];
      heldPerMinute += effG[i] * p->holdPerUse + p->holdFlat;
    }
    if (heldPerMinute > 0) {
      const auto kPen = base::min(0.6, base::max(0, fightStats->kineticPen / 100));
      const auto critMul = 1 + (base::min(100, base::max(0, fightStats->critChance)) / 100) * base::max(0, pc->rules->critMultiplier - 1);
      const auto arrive = pc->rules->mitigationBase / (pc->rules->mitigationBase + k("refTargetPlating") * (1 - kPen));
      const auto R = fightStats->weaponPower * fightStats->fireRate * critMul * arrive + damagePerMinute / fightSecondsPerMinute +
                     pc->allies * k("allyFollowUp");
      const auto H = heldPerMinute / F;
      const auto guarantees = C * heldPerMinute * R * k("controlEnables");
      const auto chained = base::max(0, H - k("chainFreeSeconds"));
      const auto chains = (C * F * k("stunPerSecond") * chained * chained) / k("chainSeconds");
      if (!detailed) {
        total += guarantees + chains;
      } else {
        for (double i = 0; i < nPass; i++) {
          const auto share = (effG[i] * passes[i]->holdPerUse + passes[i]->holdFlat) / heldPerMinute;
          if (share <= 0) continue;
          const auto root = passes[i]->prog->nodes[0];
          for (const auto& [term, credits] : base::Array<std::tuple<std::string, double>>{
                   {"control guarantees: damage that lands while the target is held", guarantees * share},
                   {"control chains: held seconds per fight, squared", chains * share},
               }) {
            const auto line =
                base::make<PriceLine>({.program = passes[i]->prog->id, .path = root->path, .block = root->block, .term = term, .credits = credits});
            progPrices[i]->lines.push(line);
            lines.push(line);
            total += credits;
          }
        }
      }
    }
  }

  // Burst surcharge.
  {
    double perFight = 0;
    for (double i = 0; i < nPass; i++) {
      const auto p = passes[i];
      perFight += (effG[i] * base::max(0, p->damagePerUse) + base::max(0, p->damageFlat) + landedBack[i]) / F;
    }
    const auto excess = base::max(0, perFight - k("burstFree"));
    if (excess > 0) {
      const auto burst = (C * F * excess * excess) / k("burstIntegrity");
      if (!detailed) {
        total += burst;
      } else {
        for (double i = 0; i < nPass; i++) {
          const auto p = passes[i];
          const auto pm = effG[i] * base::max(0, p->damagePerUse) + base::max(0, p->damageFlat) + landedBack[i];
          const auto share = pm / F / perFight;
          if (share <= 0) continue;
          const auto root = p->prog->nodes[0];
          const auto line = base::make<PriceLine>({.program = p->prog->id,
                                                   .path = root->path,
                                                   .block = root->block,
                                                   .term = "burst: Program damage per fight, squared",
                                                   .credits = burst * share});
          progPrices[i]->lines.push(line);
          lines.push(line);
          total += burst * share;
        }
      }
    }
  }

  // Build-wide convex uptime surcharges (immune, stealth, revive, summon swarm).
  {
    double immuneTotal = 0;
    double stealthTotal = 0;
    double reviveTotal = 0;
    double summonTotal = 0;
    for (double i = 0; i < nPass; i++) {
      const auto p = passes[i];
      immuneTotal += (effG[i] * p->uptime->immune + p->uptimeFlat->immune) / F;
      stealthTotal += (effG[i] * p->uptime->stealth + p->uptimeFlat->stealth) / F;
      reviveTotal += (effG[i] * p->uptime->revive + p->uptimeFlat->revive) / F;
      summonTotal += (effG[i] * p->uptime->summon + p->uptimeFlat->summon) / F;
    }
    if (immuneTotal > 0 || stealthTotal > 0 || reviveTotal > 0 || summonTotal > 0) {
      const auto fightSecs = k("fightSeconds");
      const auto baseMit = pc->rules->mitigationBase;
      const auto ks = k("kineticShare");
      const auto armour = (baseMit + ks * base::max(0, fightStats->plating) + (1 - ks) * base::max(0, fightStats->firewall)) /
                          (baseMit + ks * pc->rules->operative->plating + (1 - ks) * pc->rules->operative->firewall);
      const auto ehpScale = base::max(1, (fightStats->integrity * armour) / 600);

      const auto addSurcharge = [&](AddSurchargeBucket bucket, double sum, double surcharge, std::string term) {
        if (surcharge <= 0 || sum <= 0) return;
        if (!detailed) {
          total += surcharge;
          return;
        }
        for (double i = 0; i < nPass; i++) {
          const base::Ref<ProgramPass> p = passes[i];
          const double share =
              (effG[i] * base::field<double>(p->uptime, base::str(bucket)) + base::field<double>(p->uptimeFlat, base::str(bucket))) / F / sum;
          if (share <= 0) continue;
          const base::Ref<CNode> root = p->prog->nodes[0];
          const base::Ref<PriceLine> line =
              base::make<PriceLine>({.program = p->prog->id, .path = root->path, .block = root->block, .term = term, .credits = surcharge * share});
          progPrices[i]->lines.push(line);
          lines.push(line);
          total += surcharge * share;
        }
      };

      const auto immuneExcess = base::max(0, immuneTotal / fightSecs - 0.25);
      if (immuneExcess > 0) {
        const auto e2 = immuneExcess * immuneExcess;
        addSurcharge(AddSurchargeBucket::immune, immuneTotal, C * k("immuneUptimeScale") * e2 * (1 + 4 * e2) * ehpScale, "immunity uptime surcharge");
      }
      const auto stealthExcess = base::max(0, stealthTotal / fightSecs - 0.25);
      if (stealthExcess > 0) {
        const auto e2 = stealthExcess * stealthExcess;
        addSurcharge(AddSurchargeBucket::stealth, stealthTotal, C * k("stealthUptimeScale") * e2 * (1 + 4 * e2), "stealth uptime surcharge");
      }
      const auto reviveExcess = base::max(0, reviveTotal - 1);
      if (reviveExcess > 0) {
        const auto e2 = reviveExcess * reviveExcess;
        addSurcharge(AddSurchargeBucket::revive, reviveTotal, C * k("reviveFreqScale") * e2 * (1 + 2 * reviveExcess) * ehpScale,
                     "revive frequency surcharge");
      }
      const auto summonExcess = base::max(0, summonTotal / fightSecs - 1.15);
      if (summonExcess > 0) {
        const auto e2 = summonExcess * summonExcess;
        addSurcharge(AddSurchargeBucket::summon, summonTotal, C * k("summonSwarmScale") * e2 * (1 + 0.5 * summonExcess), "summon swarm surcharge");
      }
    }
  }

  // Cross-Program dmg.echo synergy.
  if (hasEchos) {
    double nonEchoPerMin = 0;
    for (double i = 0; i < nPass; i++) {
      nonEchoPerMin += effG[i] * base::max(0, passes[i]->nonEchoDmgPerUse) + base::max(0, passes[i]->nonEchoDmgFlat) + landedBack[i];
    }
    const auto progBurstDps = nonEchoPerMin / fightSecondsPerMinute;
    if (progBurstDps > 0) {
      const auto echoMul = C * progBurstDps * k("echoDelayFactor") * k("echoProgramShare");
      for (double i = 0; i < nPass; i++) {
        const auto p = passes[i];
        if (p->echos.length() == 0) continue;
        for (double ei = 0; ei < p->echos.length(); ei++) {
          const auto ec = p->echos[ei];
          const auto uses = ec->flat ? 1 : effG[i];
          const auto credits = echoMul * ec->window * ec->pct * ec->arrives * uses * ec->w;
          if (credits > 0) {
            total += credits;
            if (detailed) {
              const auto line = base::make<PriceLine>({.program = p->prog->id,
                                                       .path = ec->path,
                                                       .block = "dmg.echo",
                                                       .term = "echo synergy: Program burst recorded during mark",
                                                       .credits = credits});
              progPrices[i]->lines.push(line);
              lines.push(line);
            }
          }
        }
      }
    }
  }

  // On-hit proc baseline.
  const auto procBaseK = k("procBaseValue");
  for (double i = 0; i < nPass; i++) {
    const auto p = passes[i];
    if (p->prog->proc <= 0 || p->hits <= 0) continue;
    const auto credits = C * p->prog->proc * base::max(1, p->hits) * base::max(1, effG[i]) * procBaseK;
    total += credits;
    if (detailed) {
      const auto line = base::make<PriceLine>(
          {.program = p->prog->id, .path = "root", .block = p->prog->nodes[0]->block, .term = "on-hit proc potential", .credits = credits});
      progPrices[i]->lines.push(line);
      lines.push(line);
    }
  }

  // On-hit Daemon synergy.
  if (hasOnHitDaemon) {
    const auto onHitSynK = k("onHitSynergy");
    double totalProcHits = 0;
    for (double j = 0; j < nPass; j++) {
      const auto p = passes[j];
      if (p->prog->proc > 0 && p->hits > 0) totalProcHits += p->prog->proc * p->hits * effG[j];
    }
    for (double d = 0; d < nPass; d++) {
      const auto daemon = passes[d];
      const auto trigger = daemon->prog->trigger;
      if (trigger == base::none || trigger->block != "trg.on_attack_hit" || daemon->perUse <= 0) continue;
      double procHits = totalProcHits;
      if (daemon->prog->proc > 0 && daemon->hits > 0) {
        const auto selfHits = daemon->prog->proc * daemon->hits * effG[d];
        const auto share = base::min(1, trigger->p.get("chain").orElse(base::Json(0.0)).asNumber());
        procHits -= selfHits * (1 - share);
      }
      double fires = procHits / trigger->p["every"].asNumber();
      double perHit = daemon->perUse;
      if (daemon->prog->maxCharges > 0) {
        fires = base::min(fires, base::max(0, effUses[d] - daemon->g1));
        perHit = base::max(0, daemon->perUse - daemon->wavePerUse);
      }
      const auto credits = C * perHit * fires * onHitSynK;
      if (credits > 0) {
        total += credits;
        if (detailed) {
          const auto line = base::make<PriceLine>({.program = daemon->prog->id,
                                                   .path = trigger->path,
                                                   .block = trigger->block,
                                                   .term = "on-hit synergy: triggered by Program hits",
                                                   .credits = credits});
          progPrices[d]->lines.push(line);
          lines.push(line);
        }
      }
    }
  }

  // Program/Daemon/DoT lifesteal synergy.
  if (hasLifesteal) {
    const double baseMit = pc->rules->mitigationBase;
    const double ks = k("kineticShare");
    const double armour = (baseMit + ks * base::max(0, fightStats->plating) + (1 - ks) * base::max(0, fightStats->firewall)) /
                          (baseMit + ks * pc->rules->operative->plating + (1 - ks) * pc->rules->operative->firewall);
    const auto lsFactor = C * k("lifestealProgramShare") * k("healValue") * k("lifestealCombatFactor") * armour;
    double sumDaemonDirect = 0;
    double sumProgramDirect = 0;
    double sumDot = 0;
    for (double j = 0; j < nPass; j++) {
      const auto q = passes[j];
      const auto direct = effG[j] * q->directDmgPerUse + q->directDmgFlat;
      if (q->prog->kind == ProgramKind::passive)
        sumDaemonDirect += direct;
      else
        sumProgramDirect += direct;
      sumDot += effG[j] * q->dotDmgPerUse + q->dotDmgFlat;
    }
    const auto bodyLs = base::min(0.8, base::max(0, fightStats->lifesteal / 100));
    if (bodyLs > 0) {
      const auto lr = pc->rules->lifesteal;
      const auto matched = lr->daemon * sumDaemonDirect + lr->program * sumProgramDirect + lr->dot * sumDot;
      const auto credits = lsFactor * bodyLs * matched;
      if (credits > 0) {
        total += credits;
        if (detailed) {
          lines.push(base::make<PriceLine>(
              {.program = "", .path = "", .block = "", .term = "lifesteal synergy: healing from Program damage", .credits = credits}));
        }
      }
    }
    for (double i = 0; i < nPass; i++) {
      const auto p = passes[i];
      if (p->lifesteals.length() == 0) continue;
      for (double li = 0; li < p->lifesteals.length(); li++) {
        const auto ls = p->lifesteals[li];
        double matched = 0;
        if (ls->sources.indexOf("daemon") >= 0) matched += sumDaemonDirect;
        if (ls->sources.indexOf("program") >= 0) matched += sumProgramDirect;
        if (ls->sources.indexOf("dot") >= 0) matched += sumDot;
        const auto credits = lsFactor * ls->pct * matched * ls->uptime;
        if (credits > 0) {
          total += credits;
          if (detailed) {
            const auto line = base::make<PriceLine>({.program = p->prog->id,
                                                     .path = ls->path,
                                                     .block = "def.lifesteal",
                                                     .term = "lifesteal synergy: healing from Program damage",
                                                     .credits = credits});
            progPrices[i]->lines.push(line);
            lines.push(line);
          }
        }
      }
    }
  }

  return total;
}

}  // namespace cl::sim
