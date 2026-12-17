// Shapes of the JSON files in content/. Units here are metres and seconds; rules.ts converts them to ticks.
#pragma once

#include <string>

#include "base/base.h"

namespace cl::sim {

CL_ENUM(TeamName, A, B);
CL_ENUM(DamageType, kinetic, tech, override_);
CL_ENUM(StructureKind, outer, middle, gate, core);
CL_ENUM(DroneType, melee, ranged, siege);

struct Point {
  double x;
  double y;
};
CL_FIELDS(Point, x, y);

CL_ENUM(WalkShapeTag, capsule, disc);

struct CapsuleShape {
  WalkShapeTag shape = WalkShapeTag::capsule;
  std::string tag;
  double ax;
  double ay;
  double bx;
  double by;
  double r;
};
CL_FIELDS(CapsuleShape, shape, tag, ax, ay, bx, by, r);
CL_TAG(CapsuleShape, shape);

struct DiscShape {
  WalkShapeTag shape = WalkShapeTag::disc;
  std::string tag;
  double x;
  double y;
  double r;
};
CL_FIELDS(DiscShape, shape, tag, x, y, r);
CL_TAG(DiscShape, shape);

using WalkShape = base::Union<CapsuleShape, DiscShape>;

/** The home area of a base: where its Operatives heal fast, shop and arm the sortie. */
struct MapBaseHome {
  double x;
  double y;
  double r;
};
CL_FIELDS(MapBaseHome, x, y, r);

struct MapBase {
  TeamName team;
  /** The plaza: the base's walkable disc, as the world draws it. */
  double x;
  double y;
  double r;
  /** Left out, the whole plaza is the home area (test maps). On the played maps it lies behind the Core. */
  base::Opt<base::Ref<MapBaseHome>> home = base::none;
  base::Array<base::Ref<Point>> spawns;
};
CL_FIELDS(MapBase, team, x, y, r, home, spawns);

struct MapLane {
  std::string id;
  /** From team A's base to team B's base. */
  base::Array<base::Ref<Point>> waypoints;
  /**
   * The Drones' way along the lane, from team A's end to team B's, where it is not the drawn lane's own waypoints:
   * on Backstreet the Cores stand on the lane's axis, and the Drones start and end in front of them.
   */
  base::Opt<base::Array<base::Ref<Point>>> route = base::none;
};
CL_FIELDS(MapLane, id, waypoints, route);

struct MapStructure {
  std::string id;
  TeamName team;
  base::Null<std::string> lane;
  StructureKind kind;
  double x;
  double y;
};
CL_FIELDS(MapStructure, id, team, lane, kind, x, y);

struct MapCamp {
  std::string id;
  std::string type;
  TeamName side;
  std::string half;
  base::Null<std::string> buff;
  double x;
  double y;
};
CL_FIELDS(MapCamp, id, type, side, half, buff, x, y);

struct MapObjective {
  std::string id;
  std::string type;
  double x;
  double y;
};
CL_FIELDS(MapObjective, id, type, x, y);

struct MapCover {
  double id;
  double x;
  double y;
  double w;
  double h;
};
CL_FIELDS(MapCover, id, x, y, w, h);

struct MapData {
  std::string id;
  std::string name;
  std::string layout;
  double metresPerPixel;
  double width;
  double height;
  base::Array<WalkShape> walkable;
  base::Array<base::Ref<MapBase>> bases;
  base::Array<base::Ref<MapLane>> lanes;
  base::Array<base::Ref<MapStructure>> structures;
  base::Array<base::Ref<MapCamp>> camps;
  base::Array<base::Ref<MapObjective>> objectives;
  base::Array<base::Ref<MapCover>> cover;
};
CL_FIELDS(MapData, id, name, layout, metresPerPixel, width, height, walkable, bases, lanes, structures, camps, objectives, cover);

struct AttackData {
  double damage;
  DamageType type;
  double range;
  double attacksPerSecond;
  /** Metres per second; 0 means the hit lands in the tick of the attack. */
  double projectileSpeed;
};
CL_FIELDS(AttackData, damage, type, range, attacksPerSecond, projectileSpeed);

struct DroneTypeData {
  double integrity;
  double radius;
  double plating;
  double firewall;
  bool prefersStructures;
  double lastHitCredits;
  base::Ref<AttackData> attack;
};
CL_FIELDS(DroneTypeData, integrity, radius, plating, firewall, prefersStructures, lastHitCredits, attack);

struct StructureData {
  double integrity;
  double radius;
  double plating;
  double firewall;
  double credits;
  base::Ref<AttackData> attack;
};
CL_FIELDS(StructureData, integrity, radius, plating, firewall, credits, attack);

struct GateData : StructureData {
  double downSeconds;
  double returnIntegrityFraction;
  double reinforcementSiegeDrones;
};
CL_FIELDS_EXTENDS(GateData, StructureData, downSeconds, returnIntegrityFraction, reinforcementSiegeDrones);

struct CoreData : StructureData {
  double allGatesDownAttackRateFactor;
};
CL_FIELDS_EXTENDS(CoreData, StructureData, allGatesDownAttackRateFactor);

CL_ENUM(AugmentStat, attackDamage, integrity, regen, plating, firewall, radius, resilience, attacksPerSecond, attackRange, projectileSpeed,
        critChance, lifesteal, kineticPen, techPen, healPower, moveSpeed, visionRange, compute, bandwidth, bandwidthRegen, energy, energyRegen,
        rechargeHaste);

struct LifestealRatesData {
  double basicAttack;
  double program;
  double daemon;
  double dot;
  double droneFactor;
};
CL_FIELDS(LifestealRatesData, basicAttack, program, daemon, dot, droneFactor);

/**
 * One purchasable stat step. Augments carry no price of their own: the price of a build is P(E) over the whole
 * build (pricing/price.ts), in which every stat has its term.
 */
struct AugmentData {
  AugmentStat stat;
  double perLevel;
  /** Resource Augments (bandwidth, energy): regeneration per second gained per level. */
  base::Opt<double> regenPerLevel = base::none;
  /** Physical chassis Augment (chassis): maximum Integrity gained per level alongside hit radius. */
  base::Opt<double> integrityPerLevel = base::none;
  /**
   * The reference level: the range the balance was measured on, up to which a level always gives its full
   * step. It is no cap; what levels beyond it are worth is in statLimits.ts.
   */
  double maxLevel;
};
CL_FIELDS(AugmentData, stat, perLevel, regenPerLevel, integrityPerLevel, maxLevel);

/** Engineering limits and shared numbers of the Program runtime. */
struct ProgramSettings {
  /** Program damage against structures is multiplied by this (v2 section 38). */
  double structureDamageFactor;
  double maxProgramsPerBuild;
  double maxNodesPerProgram;
  /** Largest number of effect resolutions one activation may expand to (server safety, v2 section 32). */
  double expansionLimit;
  /**
   * Control fatigue (docs/design/programs.md, chapter 9): a stun or knock-up on an Operative that is still held,
   * or was released less than `controlFatigueSeconds` ago, lasts `controlFatigueFactor` times as long as the
   * one before it. Left out or 0 seconds, the rule is off.
   */
  base::Opt<double> controlFatigueSeconds = base::none;
  base::Opt<double> controlFatigueFactor = base::none;
};
CL_FIELDS(ProgramSettings, structureDamageFactor, maxProgramsPerBuild, maxNodesPerProgram, expansionLimit, controlFatigueSeconds,
          controlFatigueFactor);

/**
 * Rule variants for the case "a cleared wave pushes the lane" (balance round 1). Every one of them is
 * a switch: with the values marked "off" the rules are exactly those without the block.
 */
struct WaveRulesData {
  /** Program damage on Drones is multiplied by this, like `structureDamageFactor` on structures. Off: 1. */
  double programDroneDamageFactor;
  /**
   * One hit of an area (a circle, a nova, a cone, a line area, a pulse of a zone) deals at most this many Drones'
   * worth of its damage to Drones: if it touches more, they share that amount equally. 1 = the damage is split
   * among the Drones touched. Off: 0.
   */
  double areaDroneHits;
  /**
   * A structure's shot that hits a Drone also damages the other enemy Drones within this many metres of it, for
   * `structureSplashShare` of its damage. Off: radius 0.
   */
  double structureSplashRadius;
  double structureSplashShare;
  /**
   * Reinforcement for the side that is pushed back: when a wave is created and an enemy Drone of the lane stands
   * further than this share of the lane's length from its own end (0.5 is the middle), the team's wave on that
   * lane comes with the extra Drones of `reinforceDrones`. Off: 0.
   */
  double reinforceFrontShare;
  base::Record<double> reinforceDrones;
  /** Damage of Drones on structures is multiplied by this. Off: 1. */
  double droneStructureDamageFactor;
  /**
   * Damage of lane Drones on Operatives is multiplied by this (balance round 3: at full damage Drones
   * were too strong against Operatives). Drones against Drones and against structures keep their damage. Off: 1;
   * optional, so that patches and fixtures written before it stay valid.
   */
  base::Opt<double> droneOperativeDamageFactor = base::none;
  /**
   * A structure that faces a wave alone fires faster: while no Drone of its own team stands within `guardRange`
   * metres of it (centre to edge), the time between two of its shots at Drones is multiplied by this (0.5 = twice
   * as fast). Its shots at Operatives keep their rate. Off: 1.
   */
  double loneStructureCooldownFactor;
  double guardRange;
};
CL_FIELDS(WaveRulesData, programDroneDamageFactor, areaDroneHits, structureSplashRadius, structureSplashShare, reinforceFrontShare, reinforceDrones,
          droneStructureDamageFactor, droneOperativeDamageFactor, loneStructureCooldownFactor, guardRange);

/** The Program every Operative owns without buying it; `definition` is a Program definition (programs/types.ts). */
struct InnateUplinkData {
  bool enabled;
  base::Json definition;
};
CL_FIELDS(InnateUplinkData, enabled, definition);

/** One coefficient of content/pricing.json with its rationale and whether it is a provisional first estimate. */
struct PricingCoefficient {
  double value;
  std::string why;
  /** True for new-mechanic coefficients set by first estimate and not yet fitted by a balancing round. */
  base::Opt<bool> provisional = base::none;
};
CL_FIELDS(PricingCoefficient, value, why, provisional);
CL_JSON_ORDER(PricingCoefficient, value, provisional);

/** content/pricing.json: every coefficient of P(E) with its one-line reason. */
struct PricingData {
  double version;
  base::Record<base::Ref<PricingCoefficient>> coefficients;
};
CL_FIELDS(PricingData, version, coefficients);

struct CampTypeData {
  double count;
  /** Seconds until this camp returns after it was cleared; left out, `camps.respawnSeconds`. */
  base::Opt<double> respawnSeconds = base::none;
  double integrity;
  double radius;
  double moveSpeed;
  double plating;
  double firewall;
  double credits;
  base::Ref<AttackData> attack;
};
CL_FIELDS(CampTypeData, count, respawnSeconds, integrity, radius, moveSpeed, plating, firewall, credits, attack);

/**
 * A buff of a neutral camp (M5). Its whole effect is a list of Program definitions that the holder is granted for
 * the duration: the same blocks, runtime and statuses as purchased Programs, outside the build and without a price.
 * Besides the public vocabulary they may use the rule-only blocks of programs/blocks/obj.ts.
 */
struct BuffData {
  bool implemented;
  std::string note;
  /** Seconds the buff lasts from the moment a fresh pickup is collected. */
  double durationSeconds;
  /** Granted while the buff is held. Ids are lower-case like every Program id. */
  base::Array<base::Json> programs;
};
CL_FIELDS(BuffData, implemented, note, durationSeconds, programs);
CL_JSON_ORDER(BuffData, implemented, durationSeconds);

/** Unit numbers shared by the Wrecker in its pit and the mech on a lane. */
struct ObjectiveUnitData {
  double integrity;
  double radius;
  double moveSpeed;
  double plating;
  double firewall;
  base::Ref<AttackData> attack;
};
CL_FIELDS(ObjectiveUnitData, integrity, radius, moveSpeed, plating, firewall, attack);

/** The Relay: held by standing at it; while held it gives sight of the trench and Credits (M5). */
struct RelayData {
  bool implemented;
  std::string note;
  double radius;
  /** Match time from which it can be captured. */
  double firstSeconds;
  /** Metres around the mast (centre to centre) within which an Operative counts. */
  double captureRadius;
  /** Seconds a team must stand there, uncontested, to take it. */
  double captureSeconds;
  /** Seconds after a capture during which it cannot be taken. */
  double lockSeconds;
  /** Credits per second to every member of the holding team. */
  double incomePerSecond;
  /** Tags of the map's walkable shapes the holder sees (the trench and its pits). */
  base::Array<std::string> visionTags;
};
CL_FIELDS(RelayData, implemented, note, radius, firstSeconds, captureRadius, captureSeconds, lockSeconds, incomePerSecond, visionTags);
CL_JSON_ORDER(RelayData, implemented, radius);

struct WreckerDataMech : ObjectiveUnitData {
  double visionRange;
  double killCredits;
};
CL_FIELDS_EXTENDS(WreckerDataMech, ObjectiveUnitData, visionRange, killCredits);
CL_JSON_ORDER(WreckerDataMech, integrity, radius, moveSpeed, plating, firewall, visionRange, killCredits);

/** The Wrecker: a neutral machine in its pit; the team that destroys it gets a mech on a lane (M5). */
struct WreckerData {
  bool implemented;
  std::string note;
  double firstSpawnSeconds;
  /** Seconds after it was taken until the neutral machine stands in its pit again. */
  double respawnSeconds;
  double leashRange;
  /** Fraction of its Integrity it recovers per second while nobody fights it. */
  double resetRegenFractionPerSecond;
  /** Seconds between two looks for the attacker with the most Integrity. */
  double retargetSeconds;
  /** Credits to every member of the team that took it. */
  double teamCredits;
  base::Ref<ObjectiveUnitData> neutral;
  /** Seconds between the take and the mech setting off from the pit. */
  double joinDelaySeconds;
  base::Ref<WreckerDataMech> mech;
};
CL_FIELDS(WreckerData, implemented, note, firstSpawnSeconds, respawnSeconds, leashRange, resetRegenFractionPerSecond, retargetSeconds, teamCredits,
          neutral, joinDelaySeconds, mech);

struct BalanceDataMitigation {
  double base_;
};
CL_FIELDS(BalanceDataMitigation, base_);

struct BalanceDataOperativeGuard {
  double leash;
  double answerSeconds;
  double pauseSeconds;
};
CL_FIELDS(BalanceDataOperativeGuard, leash, answerSeconds, pauseSeconds);

struct BalanceDataOperative {
  double integrity;
  double regenPerSecond;
  double moveSpeed;
  double radius;
  double visionRange;
  double plating;
  double firewall;
  /** Scaling stat of Programs (v2 section 8). */
  double compute;
  double bandwidth;
  double bandwidthRegenPerSecond;
  double energy;
  double energyRegenPerSecond;
  /** Basic-attack critical strike damage multiplier (default 1.75). */
  base::Opt<double> critMultiplier = base::none;
  /** Seconds an Operative stays visible through cover after it attacks or casts (default 2). */
  base::Opt<double> revealAfterActSeconds = base::none;
  /**
   * Standing guard (systems/orders.ts): an Operative without an order attacks enemies in attack range and answers
   * whoever damages it. It goes at most `leash` metres from its place for that, answers an attacker for
   * `answerSeconds`, and takes nothing by itself for `pauseSeconds` after a gap closer of its own. Absent or a
   * leash of 0: off, and an Operative without an order does nothing.
   */
  base::Opt<base::Ref<BalanceDataOperativeGuard>> guard = base::none;
  /** Body-stat lifesteal effectiveness by damage source and against Drones. */
  base::Opt<base::Ref<LifestealRatesData>> lifesteal = base::none;
  base::Ref<AttackData> attack;
};
CL_FIELDS(BalanceDataOperative, integrity, regenPerSecond, moveSpeed, radius, visionRange, plating, firewall, compute, bandwidth,
          bandwidthRegenPerSecond, energy, energyRegenPerSecond, critMultiplier, revealAfterActSeconds, guard, lifesteal, attack);

struct BalanceDataDrones {
  double waveIntervalSeconds;
  double firstWaveSeconds;
  double siegeEveryNthWave;
  double moveSpeed;
  double acquisitionRange;
  double visionRange;
  /** Optional symmetric escalation: Integrity and damage of new Drones grow by this fraction per minute. */
  base::Opt<double> growthPerMinute = base::none;
  base::Record<double> wave;
  base::Record<base::Ref<DroneTypeData>, DroneType> types;
};
CL_FIELDS(BalanceDataDrones, waveIntervalSeconds, firstWaveSeconds, siegeEveryNthWave, moveSpeed, acquisitionRange, visionRange, growthPerMinute,
          wave, types);

struct BalanceDataStructures {
  double visionRange;
  base::Ref<StructureData> outer;
  base::Ref<StructureData> middle;
  base::Ref<GateData> gate;
  base::Ref<CoreData> core;
};
CL_FIELDS(BalanceDataStructures, visionRange, outer, middle, gate, core);

struct BalanceDataCredits {
  double start;
  double passivePerSecond;
  double denyShare;
  double denyRewardRange;
  double kill;
  double assistShared;
  double assistWindowSeconds;
  /** Share of P(old) - P(new) paid back when committing a cheaper build (0 to 1, default 1). */
  base::Opt<double> sellRefund = base::none;
  /** Optional seconds after casting or triggering a Program during which it remains reserved (default 0 = off). */
  base::Opt<double> usedProgramLockSeconds = base::none;
};
CL_FIELDS(BalanceDataCredits, start, passivePerSecond, denyShare, denyRewardRange, kill, assistShared, assistWindowSeconds, sellRefund,
          usedProgramLockSeconds);

struct BalanceDataRespawn {
  double baseSeconds;
  double perMinuteSeconds;
  double maxSeconds;
};
CL_FIELDS(BalanceDataRespawn, baseSeconds, perMinuteSeconds, maxSeconds);

struct BalanceDataBaseSortie {
  double haste;
  double seconds;
};
CL_FIELDS(BalanceDataBaseSortie, haste, seconds);

struct BalanceDataBase {
  double regenFractionPerSecond;
  /**
   * The sortie: an Operative that leaves its base (after a respawn, a purchase, an Uplink) walks faster by
   * `haste` (1 = twice as fast) for `seconds`, until it takes damage. Absent or 0 seconds: off.
   */
  base::Opt<base::Ref<BalanceDataBaseSortie>> sortie = base::none;
};
CL_FIELDS(BalanceDataBase, regenFractionPerSecond, sortie);

struct BalanceDataCamps {
  double firstSpawnSeconds;
  double respawnSeconds;
  double leashRange;
  double resetRegenFractionPerSecond;
  double pickupSeconds;
  base::Record<base::Ref<CampTypeData>> types;
};
CL_FIELDS(BalanceDataCamps, firstSpawnSeconds, respawnSeconds, leashRange, resetRegenFractionPerSecond, pickupSeconds, types);

struct BalanceDataObjectives {
  base::Ref<RelayData> relay;
  base::Ref<WreckerData> wrecker;
};
CL_FIELDS(BalanceDataObjectives, relay, wrecker);

struct BalanceData {
  double version;
  double tickRate;
  base::Ref<BalanceDataMitigation> mitigation;
  base::Ref<BalanceDataOperative> operative;
  base::Ref<ProgramSettings> programs;
  /**
   * The Uplink as part of every Operative (balance round 2, a switch): with `enabled` every Operative holds the
   * Program `definition` from the first tick. It is not part of the price P(E), cannot be sold or replaced, and
   * its id is reserved. Left out or not enabled, the Uplink is a Program like any other that a build has to buy.
   */
  base::Opt<base::Ref<InnateUplinkData>> innateUplink = base::none;
  /** Optional rule variants for wave clearing; left out, all of them are off. */
  base::Opt<base::Ref<WaveRulesData>> waveRules = base::none;
  base::Ref<BalanceDataDrones> drones;
  base::Ref<BalanceDataStructures> structures;
  base::Ref<BalanceDataCredits> credits;
  base::Ref<BalanceDataRespawn> respawn;
  base::Ref<BalanceDataBase> base_;
  base::Record<base::Ref<AugmentData>> augments;
  base::Ref<BalanceDataCamps> camps;
  base::Record<base::Ref<BuffData>> buffs;
  base::Ref<BalanceDataObjectives> objectives;
};
CL_FIELDS(BalanceData, version, tickRate, mitigation, operative, programs, innateUplink, waveRules, drones, structures, credits, respawn, base_,
          augments, camps, buffs, objectives);

struct ModeDataDefaultBots {
  std::string type;
  std::string lane;
};
CL_FIELDS(ModeDataDefaultBots, type, lane);

struct ModeData {
  base::Array<std::string> maps;
  double teamSize;
  /** Length of a command window in ticks. */
  double windowTicks;
  std::string automation;
  // Optional patch on top of balance.json for this mode (same shape, any subset). Lets a mode set its own pace.
  base::Opt<base::Record<base::Json>> balanceOverrides = base::none;
  base::Opt<base::Array<base::Ref<ModeDataDefaultBots>>> defaultBots = base::none;
};
CL_FIELDS(ModeData, maps, teamSize, windowTicks, automation, balanceOverrides, defaultBots);

}  // namespace cl::sim
