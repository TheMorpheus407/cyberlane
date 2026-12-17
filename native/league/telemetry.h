// What players actually did in a match, counted from the authoritative event record: hits and damage by target
// class and by source (basic attack or Program), last hits, metres walked, damage taken. The price function
// prices recharge sources by "the highest rate reachable in play" and attacks by the share of time they land on
// each class of target; these counts are where those numbers come from (cli/rates.ts).
#pragma once

#include <string>

#include "base/base.h"
#include "sim/context.h"
#include "sim/types.h"

namespace cl::league {

/** Target classes as recharge sources name them, plus structures. */
base::Array<std::string> TARGET_CLASSES();

struct SeatTelemetry {
  double seat;
  /** Seconds the Operative was alive. */
  double aliveSeconds;
  /** Metres walked on its own feet. */
  double metres;
  /** Basic attacks the Operative could have made while alive, at the fire rate it had at each moment. */
  double attackSlots;
  /** Maximum Integrity summed over the seconds alive: divided by `aliveSeconds` it is the mean size of the pool. */
  double maxIntegritySeconds;
  /** Seconds alive without walking, and seconds alive inside a cover patch. */
  double stillSeconds;
  double coverSeconds;
  /** Exchanges of damage with enemy Operatives: how many, and how long they lasted in all. */
  double engagements;
  double engagedSeconds;
  /** Direct hits and damage dealt, by target class, for basic attacks and for Programs. */
  base::Record<double> attackHits;
  base::Record<double> programHits;
  base::Record<double> attackDamage;
  base::Record<double> programDamage;
  /** Integrity lost, by the class of what dealt it (enemyOperative, enemyDrone, neutral, structure). */
  base::Record<double> damageTaken;
  /** Killing blows on enemy Drones by basic attack and by Program, and denies. */
  double lastHitsByAttack;
  double lastHitsByProgram;
  double denies;
  /** Kills plus assists. */
  double takedowns;
  double casts;
};
CL_FIELDS(SeatTelemetry, seat, aliveSeconds, metres, attackSlots, maxIntegritySeconds, stillSeconds, coverSeconds, engagements, engagedSeconds,
          attackHits, programHits, attackDamage, programDamage, damageTaken, lastHitsByAttack, lastHitsByProgram, denies, takedowns, casts);

/** Sources of damage as the team numbers tell them apart. */
base::Array<std::string> DAMAGE_SOURCES();

/**
 * What a team did to the lane: where the damage to structures and to Drones came from, and how long its Drones
 * and Operatives stood at enemy structures. These are the numbers behind "what does a cleared wave buy"
 * (cli/anatomy.ts).
 */
struct TeamTelemetry {
  double team;
  /** Damage dealt to enemy structures by basic attacks of Operatives, by Programs and by Drones. */
  base::Record<double> structureDamage;
  /** Damage dealt to enemy Drones, by the same sources and by structures. */
  base::Record<double> droneDamage;
  /** Damage dealt to enemy Operatives, by the same sources. */
  base::Record<double> operativeDamage;
  /** Seconds lived by the team's Drones, and the part of them spent in the attack range of a standing enemy structure. */
  double droneSeconds;
  double droneSecondsAtStructure;
  /**
   * Seconds the team's Operatives spent in the attack range of a standing enemy structure, and the part of them
   * with at least two Drones of their team in that range too (the structure shoots Drones first).
   */
  double operativeSecondsAtStructure;
  double operativeSecondsCovered;
};
CL_FIELDS(TeamTelemetry, team, structureDamage, droneDamage, operativeDamage, droneSeconds, droneSecondsAtStructure, operativeSecondsAtStructure,
          operativeSecondsCovered);

class TelemetryCollector {
 public:
  virtual ~TelemetryCollector() = default;
  /** Call after every tick. */
  virtual void tick(base::Ref<sim::World> world) = 0;
  /** Call at every window boundary, before the events of the window are cleared, and once at the end. */
  virtual void window(base::Ref<sim::World> world) = 0;
  virtual base::Array<base::Ref<SeatTelemetry>> result() = 0;
  virtual base::Array<base::Ref<TeamTelemetry>> teams() = 0;
};

base::Ref<TelemetryCollector> createTelemetry(base::Ref<sim::MatchContext> ctx, base::Ref<sim::World> world);

}  // namespace cl::league
