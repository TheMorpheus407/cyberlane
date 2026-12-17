// Converts balance data (metres, seconds) into the tick-based numbers the simulation runs on.
#pragma once

#include <string>

#include "base/base.h"
#include "sim/content/data.h"

namespace cl::sim {

/** The wave rules with every variant off: the rules as they are without the block in content/balance.json. */
base::Ref<WaveRulesData> WAVE_RULES_OFF();

struct AttackRules {
  double damage;
  DamageType type;
  double range;
  /** Ticks between two attacks. */
  double cooldown;
  /** Attacks per second as written in the data; buffs and Augments add to this before it becomes ticks. */
  double aps;
  /** Metres per tick; 0 = the hit lands in the tick of the attack. */
  double projSpeed;
};
CL_FIELDS(AttackRules, damage, type, range, cooldown, aps, projSpeed);

struct UnitRules {
  double maxHp;
  double radius;
  double plating;
  double firewall;
  /** Metres per tick. */
  double speed;
  double vision;
  /** Integrity per tick. */
  double regen;
  base::Ref<AttackRules> attack;
};
CL_FIELDS(UnitRules, maxHp, radius, plating, firewall, speed, vision, regen, attack);

struct DroneRules : UnitRules {
  bool prefersStructures;
  double reward;
};
CL_FIELDS_EXTENDS(DroneRules, UnitRules, prefersStructures, reward);

struct StructureRules : UnitRules {
  double credits;
};
CL_FIELDS_EXTENDS(StructureRules, UnitRules, credits);

struct CampRules : UnitRules {
  double count;
  double credits;
  /** Ticks until the camp returns after it was cleared. */
  double respawn;
};
CL_FIELDS_EXTENDS(CampRules, UnitRules, count, credits, respawn);

/** The Relay in ticks (M5). */
struct RelayRules {
  bool on;
  double first;
  double captureRadius;
  double captureTicks;
  double lockTicks;
  double incomePerSecond;
  base::Array<std::string> visionTags;
};
CL_FIELDS(RelayRules, on, first, captureRadius, captureTicks, lockTicks, incomePerSecond, visionTags);

/** The Wrecker in ticks (M5). */
struct WreckerRules {
  bool on;
  double firstSpawn;
  double respawn;
  double leash;
  double resetRegenPerTick;
  double retarget;
  double teamCredits;
  base::Ref<UnitRules> neutral;
  double joinDelay;
  base::Ref<UnitRules> mech;
  double mechReward;
};
CL_FIELDS(WreckerRules, on, firstSpawn, respawn, leash, resetRegenPerTick, retarget, teamCredits, neutral, joinDelay, mech, mechReward);

struct RulesBandwidth {
  double max;
  double regen;
};
CL_FIELDS(RulesBandwidth, max, regen);

struct RulesEnergy {
  double max;
  double regen;
};
CL_FIELDS(RulesEnergy, max, regen);

struct RulesReinforce {
  DroneType type;
  double count;
};
CL_FIELDS(RulesReinforce, type, count);

struct RulesDronesWave {
  DroneType type;
  double count;
};
CL_FIELDS(RulesDronesWave, type, count);

struct RulesDrones {
  double waveInterval;
  double firstWave;
  double siegeEvery;
  double acquisition;
  double growthPerMinute;
  /** Wave composition in a fixed order. */
  base::Array<base::Ref<RulesDronesWave>> wave;
  base::Record<base::Ref<DroneRules>, DroneType> types;
};
CL_FIELDS(RulesDrones, waveInterval, firstWave, siegeEvery, acquisition, growthPerMinute, wave, types);

struct RulesGate {
  double downTicks;
  double returnFraction;
  double reinforcementSiege;
};
CL_FIELDS(RulesGate, downTicks, returnFraction, reinforcementSiege);

struct RulesCredits {
  double start;
  double passivePerSecond;
  double denyShare;
  double denyRange;
  double kill;
  double assistShared;
  double assistWindow;
  double sellRefund;
  double usedProgramLockTicks;
};
CL_FIELDS(RulesCredits, start, passivePerSecond, denyShare, denyRange, kill, assistShared, assistWindow, sellRefund, usedProgramLockTicks);

struct RulesRespawn {
  double base_;
  double perMinute;
  double max;
};
CL_FIELDS(RulesRespawn, base_, perMinute, max);

struct RulesSortie {
  double haste;
  double ticks;
};
CL_FIELDS(RulesSortie, haste, ticks);

struct RulesGuard {
  double leash;
  double answerTicks;
  double pauseTicks;
};
CL_FIELDS(RulesGuard, leash, answerTicks, pauseTicks);

struct RulesCamps {
  double firstSpawn;
  double respawn;
  double leash;
  double resetRegenPerTick;
  double pickupTicks;
  base::Record<base::Ref<CampRules>> types;
};
CL_FIELDS(RulesCamps, firstSpawn, respawn, leash, resetRegenPerTick, pickupTicks, types);

struct Rules {
  double tickRate;
  double mitigationBase;
  base::Ref<UnitRules> operative;
  /** Unmodified attack rate of an Operative, for the fire-rate Augment. */
  double operativeAttacksPerSecond;
  double operativeSpeedPerSecond;
  /** Resources and the scaling stat of the regulation Operative. Regeneration is per tick. */
  double operativeCompute;
  /** Critical strike damage multiplier on Operative basic attacks (default 1.75). */
  double critMultiplier;
  /** Ticks an Operative stays visible through cover after it attacks or casts (spec v3 section 7, concealment). */
  double revealAfterActTicks;
  /** Body-stat lifesteal effectiveness rates by source kind and against Drones. */
  base::Ref<LifestealRatesData> lifesteal;
  base::Ref<RulesBandwidth> bandwidth;
  base::Ref<RulesEnergy> energy;
  base::Ref<ProgramSettings> programs;
  /** Definitions of the Programs every Operative holds without buying them (the Uplink, if its switch is on). */
  base::Array<base::Json> innate;
  /** Rule variants for wave clearing; every one is off unless content/balance.json switches it on. */
  base::Ref<WaveRulesData> waves;
  /** Extra Drones of a reinforced wave, in a fixed order. */
  base::Array<base::Ref<RulesReinforce>> reinforce;
  base::Ref<RulesDrones> drones;
  base::Record<base::Ref<StructureRules>, StructureKind> structures;
  base::Ref<RulesGate> gate;
  double coreAllGatesDownRateFactor;
  base::Ref<RulesCredits> credits;
  base::Ref<RulesRespawn> respawn;
  /** Fraction of maximum Integrity per tick. */
  double baseRegenPerTick;
  /** The sortie out of the own base: share of extra speed and how many ticks it lasts; 0 ticks = off. */
  base::Ref<RulesSortie> sortie;
  /** Standing guard of an Operative without an order (systems/orders.ts): the leash in metres (0 = off) and its two times in ticks. */
  base::Ref<RulesGuard> guard;
  base::Record<base::Ref<AugmentData>> augments;
  /** Augment ids in a fixed (sorted) order. */
  base::Array<std::string> augmentIds;
  base::Ref<RulesCamps> camps;
  /** Buff name to its length in ticks; only buffs that are implemented. */
  base::Record<double> buffTicks;
  base::Ref<RelayRules> relay;
  base::Ref<WreckerRules> wrecker;
};
CL_FIELDS(Rules, tickRate, mitigationBase, operative, operativeAttacksPerSecond, operativeSpeedPerSecond, operativeCompute, critMultiplier,
          revealAfterActTicks, lifesteal, bandwidth, energy, programs, innate, waves, reinforce, drones, structures, gate, coreAllGatesDownRateFactor,
          credits, respawn, baseRegenPerTick, sortie, guard, augments, augmentIds, camps, buffTicks, relay, wrecker);

/** Whole ticks between attacks for a rate in attacks per second; at least one tick. */
double cooldownTicks(double tickRate, double attacksPerSecond);

// Returns a copy of `base` with `patch` laid over it: objects merge key by key, everything else is replaced.
// Used for the per-mode balance overrides. Keys that the base does not have are rejected, to catch typos.
//
// Written by hand (no rule of the guide covers a function over objects of any shape): the TypeScript walks
// the object itself, here the record is walked in its JSON form and read back. The values are the same; unlike in
// TypeScript, a nested object the patch does not touch is a copy and not the same object as in `base`.
template <typename T>
T mergeBalance(T base_, base::Json patch, std::string path = "balance") {
  if (patch.isUndefined()) return base_;
  const auto isObject = [&](base::Json v) {
    return v.isObject();
  };
  const base::Json value = base::toJson(base_);
  if (!isObject(value) || !isObject(patch)) return base::fromJson<T>(patch, path);
  const auto out = value.asObject().clone();
  for (const auto& key : patch.asObject().keys().sort()) {
    if (!value.asObject().has(key)) throw base::Error(base::cat("override of unknown value ", path, ".", key));
    out.set(key, mergeBalance(value[key], patch[key], base::cat(path, ".", key)));
  }
  return base::fromJson<T>(out, path);
}

base::Ref<Rules> compileRules(base::Ref<BalanceData> b);

}  // namespace cl::sim
