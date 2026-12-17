// Converts balance data (metres, seconds) into the tick-based numbers the simulation runs on.
#include "sim/content/rules.h"

namespace cl::sim {

static base::Ref<AttackRules> attackRules(double tickRate, base::Ref<AttackData> a);

/** The wave rules with every variant off: the rules as they are without the block in content/balance.json. */
base::Ref<WaveRulesData> WAVE_RULES_OFF() {
  static thread_local const auto value = base::make<WaveRulesData>({
      .programDroneDamageFactor = 1,
      .areaDroneHits = 0,
      .structureSplashRadius = 0,
      .structureSplashShare = 1,
      .reinforceFrontShare = 0,
      .reinforceDrones = {},
      .droneStructureDamageFactor = 1,
      .droneOperativeDamageFactor = 1,
      .loneStructureCooldownFactor = 1,
      .guardRange = 12,
  });
  return value;
}

/** Whole ticks between attacks for a rate in attacks per second; at least one tick. */
double cooldownTicks(double tickRate, double attacksPerSecond) {
  return base::max(1, base::round(tickRate / attacksPerSecond));
}

static base::Ref<AttackRules> attackRules(double tickRate, base::Ref<AttackData> a) {
  return base::make<AttackRules>({
      .damage = a->damage,
      .type = a->type,
      .range = a->range,
      .cooldown = cooldownTicks(tickRate, a->attacksPerSecond),
      .aps = a->attacksPerSecond,
      .projSpeed = a->projectileSpeed / tickRate,
  });
}

base::Ref<Rules> compileRules(base::Ref<BalanceData> b) {
  const double hz = b->tickRate;
  const auto ticks = [&](double seconds) {
    return base::round(seconds * hz);
  };
  const auto droneType = [&](DroneType t) {
    const auto d = b->drones->types[t];
    return base::make<DroneRules>({
        {
            .maxHp = d->integrity,
            .radius = d->radius,
            .plating = d->plating,
            .firewall = d->firewall,
            .speed = b->drones->moveSpeed / hz,
            .vision = b->drones->visionRange,
            .regen = 0,
            .attack = attackRules(hz, d->attack),
        },
        d->prefersStructures,
        d->lastHitCredits,
    });
  };
  const auto structure = [&](StructureKind k) {
    const auto s = base::field<base::Ref<StructureData>>(b->structures, base::str(k));
    return base::make<StructureRules>({
        {
            .maxHp = s->integrity,
            .radius = s->radius,
            .plating = s->plating,
            .firewall = s->firewall,
            .speed = 0,
            .vision = b->structures->visionRange,
            .regen = 0,
            .attack = attackRules(hz, s->attack),
        },
        s->credits,
    });
  };
  const base::Record<base::Ref<CampRules>> campTypes;
  for (const auto& id : b->camps->types.keys().sort()) {
    const auto c = b->camps->types[id];
    campTypes.set(id, base::make<CampRules>({
                          {
                              .maxHp = c->integrity,
                              .radius = c->radius,
                              .plating = c->plating,
                              .firewall = c->firewall,
                              .speed = c->moveSpeed / hz,
                              .vision = 0,
                              .regen = 0,
                              .attack = attackRules(hz, c->attack),
                          },
                          c->count,
                          c->credits,
                          ticks(c->respawnSeconds.orElse(b->camps->respawnSeconds)),
                      }));
  }
  const auto unit = [&](base::Ref<ObjectiveUnitData> u, double vision) {
    return base::make<UnitRules>({
        .maxHp = u->integrity,
        .radius = u->radius,
        .plating = u->plating,
        .firewall = u->firewall,
        .speed = u->moveSpeed / hz,
        .vision = vision,
        .regen = 0,
        .attack = attackRules(hz, u->attack),
    });
  };
  const base::Record<double> buffTicks;
  for (const auto& id : b->buffs.keys().sort()) {
    if (b->buffs[id]->implemented) buffTicks.set(id, ticks(b->buffs[id]->durationSeconds));
  }
  const auto relay = b->objectives->relay;
  const auto wrecker = b->objectives->wrecker;
  const auto waves = base::make<WaveRulesData>(*WAVE_RULES_OFF());
  if (b->waveRules) {
    const auto waveRules = *b->waveRules;
    waves->programDroneDamageFactor = waveRules->programDroneDamageFactor;
    waves->areaDroneHits = waveRules->areaDroneHits;
    waves->structureSplashRadius = waveRules->structureSplashRadius;
    waves->structureSplashShare = waveRules->structureSplashShare;
    waves->reinforceFrontShare = waveRules->reinforceFrontShare;
    waves->reinforceDrones = waveRules->reinforceDrones;
    waves->droneStructureDamageFactor = waveRules->droneStructureDamageFactor;
    if (waveRules->droneOperativeDamageFactor.has()) {
      waves->droneOperativeDamageFactor = waveRules->droneOperativeDamageFactor;
    }
    waves->loneStructureCooldownFactor = waveRules->loneStructureCooldownFactor;
    waves->guardRange = waveRules->guardRange;
  }
  waves->reinforceDrones = waves->reinforceDrones.clone();
  const base::Array<base::Ref<RulesReinforce>> reinforce;
  for (const auto& t : base::Array<DroneType>{DroneType::melee, DroneType::ranged, DroneType::siege}) {
    const double count = waves->reinforceDrones.get(base::str(t)).orElse(0);
    if (count > 0) reinforce.push(base::make<RulesReinforce>({.type = t, .count = count}));
  }
  const base::Array<base::Ref<RulesDronesWave>> wave;
  for (const auto& t : base::Array<DroneType>{DroneType::melee, DroneType::ranged, DroneType::siege}) {
    const double count = b->drones->wave.get(base::str(t)).orElse(0);
    if (count > 0) wave.push(base::make<RulesDronesWave>({.type = t, .count = count}));
  }
  return base::make<Rules>({
      .tickRate = hz,
      .mitigationBase = b->mitigation->base_,
      .operative = base::make<UnitRules>({
          .maxHp = b->operative->integrity,
          .radius = b->operative->radius,
          .plating = b->operative->plating,
          .firewall = b->operative->firewall,
          .speed = b->operative->moveSpeed / hz,
          .vision = b->operative->visionRange,
          .regen = b->operative->regenPerSecond / hz,
          .attack = attackRules(hz, b->operative->attack),
      }),
      .operativeAttacksPerSecond = b->operative->attack->attacksPerSecond,
      .operativeSpeedPerSecond = b->operative->moveSpeed,
      .operativeCompute = b->operative->compute,
      .critMultiplier = b->operative->critMultiplier.orElse(1.75),
      .revealAfterActTicks = base::round((b->operative->revealAfterActSeconds.orElse(2)) * hz),
      .lifesteal = base::make<LifestealRatesData>({
          .basicAttack = b->operative->lifesteal ? (*b->operative->lifesteal)->basicAttack : 1,
          .program = b->operative->lifesteal ? (*b->operative->lifesteal)->program : 0.5,
          .daemon = b->operative->lifesteal ? (*b->operative->lifesteal)->daemon : 0.5,
          .dot = b->operative->lifesteal ? (*b->operative->lifesteal)->dot : 0.33,
          .droneFactor = b->operative->lifesteal ? (*b->operative->lifesteal)->droneFactor : 0.5,
      }),
      .bandwidth = base::make<RulesBandwidth>({.max = b->operative->bandwidth, .regen = b->operative->bandwidthRegenPerSecond / hz}),
      .energy = base::make<RulesEnergy>({.max = b->operative->energy, .regen = b->operative->energyRegenPerSecond / hz}),
      .programs = b->programs,
      .innate = b->innateUplink && (*b->innateUplink)->enabled ? base::Array<base::Json>{(*b->innateUplink)->definition} : base::Array<base::Json>{},
      .waves = waves,
      .reinforce = reinforce,
      .drones = base::make<RulesDrones>({
          .waveInterval = ticks(b->drones->waveIntervalSeconds),
          .firstWave = ticks(b->drones->firstWaveSeconds),
          .siegeEvery = b->drones->siegeEveryNthWave,
          .acquisition = b->drones->acquisitionRange,
          .growthPerMinute = b->drones->growthPerMinute.orElse(0),
          .wave = wave,
          .types = {{DroneType::melee, droneType(DroneType::melee)},
                    {DroneType::ranged, droneType(DroneType::ranged)},
                    {DroneType::siege, droneType(DroneType::siege)}},
      }),
      .structures =
          {
              {StructureKind::outer, structure(StructureKind::outer)},
              {StructureKind::middle, structure(StructureKind::middle)},
              {StructureKind::gate, structure(StructureKind::gate)},
              {StructureKind::core, structure(StructureKind::core)},
          },
      .gate = base::make<RulesGate>({
          .downTicks = ticks(b->structures->gate->downSeconds),
          .returnFraction = b->structures->gate->returnIntegrityFraction,
          .reinforcementSiege = b->structures->gate->reinforcementSiegeDrones,
      }),
      .coreAllGatesDownRateFactor = b->structures->core->allGatesDownAttackRateFactor,
      .credits = base::make<RulesCredits>({
          .start = b->credits->start,
          .passivePerSecond = b->credits->passivePerSecond,
          .denyShare = b->credits->denyShare,
          .denyRange = b->credits->denyRewardRange,
          .kill = b->credits->kill,
          .assistShared = b->credits->assistShared,
          .assistWindow = ticks(b->credits->assistWindowSeconds),
          .sellRefund = base::max(0, base::min(1, b->credits->sellRefund.orElse(1))),
          .usedProgramLockTicks = base::max(0, ticks(b->credits->usedProgramLockSeconds.orElse(0))),
      }),
      .respawn = base::make<RulesRespawn>({
          .base_ = ticks(b->respawn->baseSeconds),
          .perMinute = ticks(b->respawn->perMinuteSeconds),
          .max = ticks(b->respawn->maxSeconds),
      }),
      .baseRegenPerTick = b->base_->regenFractionPerSecond / hz,
      .sortie = base::make<RulesSortie>({
          .haste = b->base_->sortie ? (*b->base_->sortie)->haste : 0,
          .ticks = ticks(b->base_->sortie ? (*b->base_->sortie)->seconds : 0),
      }),
      .guard = base::make<RulesGuard>({
          .leash = b->operative->guard ? (*b->operative->guard)->leash : 0,
          .answerTicks = ticks(b->operative->guard ? (*b->operative->guard)->answerSeconds : 0),
          .pauseTicks = ticks(b->operative->guard ? (*b->operative->guard)->pauseSeconds : 0),
      }),
      .augments = b->augments,
      .augmentIds = b->augments.keys().sort(),
      .camps = base::make<RulesCamps>({
          .firstSpawn = ticks(b->camps->firstSpawnSeconds),
          .respawn = ticks(b->camps->respawnSeconds),
          .leash = b->camps->leashRange,
          .resetRegenPerTick = b->camps->resetRegenFractionPerSecond / hz,
          .pickupTicks = ticks(b->camps->pickupSeconds),
          .types = campTypes,
      }),
      .buffTicks = buffTicks,
      .relay = base::make<RelayRules>({
          .on = relay->implemented,
          .first = ticks(relay->firstSeconds),
          .captureRadius = relay->captureRadius,
          .captureTicks = base::max(1, ticks(relay->captureSeconds)),
          .lockTicks = ticks(relay->lockSeconds),
          .incomePerSecond = relay->incomePerSecond,
          .visionTags = relay->visionTags.slice(),
      }),
      .wrecker = base::make<WreckerRules>({
          .on = wrecker->implemented,
          .firstSpawn = ticks(wrecker->firstSpawnSeconds),
          .respawn = ticks(wrecker->respawnSeconds),
          .leash = wrecker->leashRange,
          .resetRegenPerTick = wrecker->resetRegenFractionPerSecond / hz,
          .retarget = base::max(1, ticks(wrecker->retargetSeconds)),
          .teamCredits = wrecker->teamCredits,
          .neutral = unit(wrecker->neutral, 0),
          .joinDelay = ticks(wrecker->joinDelaySeconds),
          .mech = unit(wrecker->mech, wrecker->mech->visionRange),
          .mechReward = wrecker->mech->killCredits,
      }),
  });
}

}  // namespace cl::sim
