// Camps, buffs, pickups, Sensors, the Relay, the Wrecker and its mech as the view shows them, in one shape the
// drawing, the HUD, the minimap and the sounds read (pure, tested in test/objectives.test.ts against views of the
// real core). Everything here comes from the team's own view and from published numbers (the balance the match
// started with); nothing is guessed about what the team does not see:
// - pickups: entities of kind `pickup` (`subtype` the buff, `expiresIn`, `buffs[0].ticksLeft` the time it gives);
//   a pickup that gives less than the buff's full length is the buff of a holder who died (its clock runs on);
// - buffs on Operatives: `buffs` of every seen Operative (`self.buffs` for the own one);
// - Sensors: entities of kind `sensor` (`sourceId` the holder when seen, `detects` on own Sensors);
// - the Relay and the Wrecker: `view.objectives` (public: holder, lock, up, return tick, last take and lane; by
//   sight only: a capture in progress), the Wrecker's Integrity and target from its entity while it is seen;
// - the mech: a Drone of subtype `wrecker`;
// - camps: the view says nothing about camps beyond the neutrals the team sees, so their state is inferred: members
//   in sight (up, fighting), the camp's place in sight and empty (cleared, waiting for its first spawn), a fresh
//   pickup of the camp's buff lying at its post (cleared when the pickup fell), out of sight (the last state seen).
#pragma once

#include <string>

#include "base/base.h"
#include "sim/content/data.h"
#include "sim/systems/events.h"
#include "sim/view/types.h"

namespace cl::client {

base::Array<std::string> BUFFS();

struct ObjectiveRulesOverclock {
  double regen;
  double recharge;
};
CL_FIELDS(ObjectiveRulesOverclock, regen, recharge);

/** What the adapter needs from the balance the match runs with (all public). */
struct ObjectiveRules {
  double tickRate;
  /** Ticks after the start until camps first appear. */
  double firstSpawnTicks;
  /** Ticks after clearing until a camp returns, per camp type (default for the rest). */
  double respawnTicks;
  base::Opt<base::Record<double>> respawnByType = base::none;
  /** Ticks a camp's fresh pickup lies on the ground. */
  base::Opt<double> pickupTicks = base::none;
  /** Full length of each buff in ticks. */
  base::Opt<base::Record<double>> buffTicks = base::none;
  /** Tick from which the Relay can be taken. */
  base::Opt<double> relayFirstTick = base::none;
  base::Opt<double> relayLockTicks = base::none;
  base::Opt<double> relayCaptureTicks = base::none;
  /** Credits per second every member of the holding team earns. */
  base::Opt<double> relayIncomePerSecond = base::none;
  /** The Wrecker's leash around its pit, metres. */
  base::Opt<double> wreckerLeash = base::none;
  base::Opt<double> wreckerRespawnTicks = base::none;
  /** OVERCLOCK's boosts from its definition: share added to resource regeneration and to recharges. */
  base::Opt<base::Ref<ObjectiveRulesOverclock>> overclock = base::none;
};
CL_FIELDS(ObjectiveRules, tickRate, firstSpawnTicks, respawnTicks, respawnByType, pickupTicks, buffTicks, relayFirstTick, relayLockTicks,
          relayCaptureTicks, relayIncomePerSecond, wreckerLeash, wreckerRespawnTicks, overclock);

struct CampRulesLegacy {
  double firstSpawnTicks;
  double respawnTicks;
};
CL_FIELDS(CampRulesLegacy, firstSpawnTicks, respawnTicks);

/** Back-compatible name of the camp part of the rules. */
using CampRules = base::Union<ObjectiveRules, CampRulesLegacy>;

struct ObjectiveRulesBalanceCampsTypes {
  base::Opt<double> respawnSeconds = base::none;
};
CL_FIELDS(ObjectiveRulesBalanceCampsTypes, respawnSeconds);

struct ObjectiveRulesBalanceCamps {
  double firstSpawnSeconds;
  double respawnSeconds;
  base::Opt<double> pickupSeconds = base::none;
  base::Record<base::Ref<ObjectiveRulesBalanceCampsTypes>> types;
};
CL_FIELDS(ObjectiveRulesBalanceCamps, firstSpawnSeconds, respawnSeconds, pickupSeconds, types);

struct ObjectiveRulesBalanceBuffs {
  base::Opt<bool> implemented = base::none;
  double durationSeconds;
  base::Opt<base::Json> programs = base::none;
};
CL_FIELDS(ObjectiveRulesBalanceBuffs, implemented, durationSeconds, programs);

struct ObjectiveRulesBalanceObjectivesRelay {
  base::Opt<double> firstSeconds = base::none;
  base::Opt<double> lockSeconds = base::none;
  base::Opt<double> captureSeconds = base::none;
  base::Opt<double> incomePerSecond = base::none;
};
CL_FIELDS(ObjectiveRulesBalanceObjectivesRelay, firstSeconds, lockSeconds, captureSeconds, incomePerSecond);

struct ObjectiveRulesBalanceObjectivesWrecker {
  base::Opt<double> leashRange = base::none;
  base::Opt<double> respawnSeconds = base::none;
};
CL_FIELDS(ObjectiveRulesBalanceObjectivesWrecker, leashRange, respawnSeconds);

struct ObjectiveRulesBalanceObjectives {
  base::Opt<base::Ref<ObjectiveRulesBalanceObjectivesRelay>> relay = base::none;
  base::Opt<base::Ref<ObjectiveRulesBalanceObjectivesWrecker>> wrecker = base::none;
};
CL_FIELDS(ObjectiveRulesBalanceObjectives, relay, wrecker);

struct ObjectiveRulesBalance {
  double tickRate;
  base::Ref<ObjectiveRulesBalanceCamps> camps;
  base::Opt<base::Record<base::Ref<ObjectiveRulesBalanceBuffs>>> buffs = base::none;
  base::Ref<ObjectiveRulesBalanceObjectives> objectives;
};
CL_FIELDS(ObjectiveRulesBalance, tickRate, camps, buffs, objectives);

/** The rules from a match's balance (the numbers are public: everybody plays with the same file). */
base::Ref<ObjectiveRules> objectiveRules(base::Ref<ObjectiveRulesBalance> balance);

struct PickupState {
  double id;
  std::string buff;
  double x;
  double y;
  /** Ticks until it disappears. */
  double expiresIn;
  /** Ticks the buff would last on whoever collects it now. */
  double gives;
  /** The buff of a holder who died (it gives what was left, and its clock runs on the ground). */
  bool dropped;
  /** Share of its time on the ground that is left, 0..1 (the countdown ring). */
  double left;
};
CL_FIELDS(PickupState, id, buff, x, y, expiresIn, gives, dropped, left);

struct CarrierState {
  double unitId;
  sim::TeamName team;
  std::string buff;
  double ticksLeft;
  /** Share of the buff's full length that is left, 0..1. */
  double left;
};
CL_FIELDS(CarrierState, unitId, team, buff, ticksLeft, left);

struct SensorState {
  double id;
  sim::TeamName team;
  double x;
  double y;
  /** The Operative it circles, if the team sees it. */
  base::Null<double> holderId;
  double integrity;
  double maxIntegrity;
  /** Own Sensors: sees into cover. */
  bool detects;
};
CL_FIELDS(SensorState, id, team, x, y, holderId, integrity, maxIntegrity, detects);

struct RelayState {
  std::string id;
  double x;
  double y;
  /** The mast's handle (public from the start). */
  double entityId;
  bool visible;
  /** The rules are in force (its start time has passed). */
  bool up;
  /** Before its start: the tick it opens (published number), else null. */
  base::Null<double> opensAt;
  base::Null<sim::TeamName> owner;
  /** Tick until which it cannot be taken, or null. */
  base::Null<double> lockedUntil;
  double captureRadius;
  /** Only while the team sees the mast: whose capture is in progress and how far (0..1). */
  base::Null<sim::TeamName> capturing;
  base::Null<double> progress;
};
CL_FIELDS(RelayState, id, x, y, entityId, visible, up, opensAt, owner, lockedUntil, captureRadius, capturing, progress);

struct WreckerStateSeen {
  double x;
  double y;
  double integrity;
  double maxIntegrity;
  base::Null<double> targetId;
};
CL_FIELDS(WreckerStateSeen, x, y, integrity, maxIntegrity, targetId);

struct WreckerState {
  std::string id;
  double x;
  double y;
  double entityId;
  bool visible;
  /** It stands in its pit (public). */
  bool up;
  /** Tick at which it stands in its pit again (public), null while it is up. */
  base::Null<double> respawnTick;
  /** The team that took it last, and the lane of that mech (public). */
  base::Null<sim::TeamName> lastTakenBy;
  base::Null<std::string> lane;
  double leash;
  /** The machine while the team sees it: where it is, its Integrity, what it attacks. */
  base::Null<base::Ref<WreckerStateSeen>> seen;
};
CL_FIELDS(WreckerState, id, x, y, entityId, visible, up, respawnTick, lastTakenBy, lane, leash, seen);

struct MechState {
  double id;
  sim::TeamName team;
  double x;
  double y;
  base::Null<std::string> lane;
  double integrity;
  double maxIntegrity;
};
CL_FIELDS(MechState, id, team, x, y, lane, integrity, maxIntegrity);

/** The legacy shape of the objectives (kept for the smoke report). */
struct ObjectiveState {
  std::string id;
  std::string type;
  double x;
  double y;
  base::Null<double> entityId;
  base::Null<sim::TeamName> owner;
  base::Null<std::string> lane;
};
CL_FIELDS(ObjectiveState, id, type, x, y, entityId, owner, lane);

CL_ENUM(CampPhase, unknown, waiting, up, fighting, cleared);

struct CampState {
  std::string id;
  std::string type;
  double x;
  double y;
  CampPhase phase;
  /** Members in sight. */
  double members;
  /** Tick at which a cleared camp returns, if known. */
  base::Null<double> respawnTick;
};
CL_FIELDS(CampState, id, type, x, y, phase, members, respawnTick);

struct WorldState {
  double tick;
  base::Array<base::Ref<PickupState>> pickups;
  base::Array<base::Ref<CarrierState>> carriers;
  /** The own Operative's buffs (from `self.buffs`, also while it is offline: then empty). */
  base::Array<base::Ref<CarrierState>> ownBuffs;
  base::Array<base::Ref<SensorState>> sensors;
  base::Null<base::Ref<RelayState>> relay;
  base::Null<base::Ref<WreckerState>> wrecker;
  base::Array<base::Ref<MechState>> mechs;
  base::Array<base::Ref<ObjectiveState>> objectives;
  base::Array<base::Ref<CampState>> camps;
};
CL_FIELDS(WorldState, tick, pickups, carriers, ownBuffs, sensors, relay, wrecker, mechs, objectives, camps);

struct CampMemoryLast {
  CampPhase phase;
  base::Null<double> respawnTick;
  double seenMembersTick;
};
CL_FIELDS(CampMemoryLast, phase, respawnTick, seenMembersTick);

/** What the team last knew about each camp (the view forgets what it does not see). */
class CampMemory {
 public:
  const base::Map<std::string, base::Ref<CampMemoryLast>> last = {};
};

/** The buff a pickup gives, and whether it is a dropped one, from its view (pure). */
base::Ref<PickupState> pickupOf(base::Ref<sim::EntityView> e, CampRules rules);

/**
 * A camp as a view may list it. The source reads this list off the view through a cast
 * (`(view as PlayerView & { camps?: ... }).camps`); the typed view has no such field and no server writes one today,
 * so here the list is an argument of its own, which a caller leaves out.
 */
struct ListedCamp {
  std::string id;
  bool alive;
  base::Null<double> respawnTick;
};
CL_FIELDS(ListedCamp, id, alive, respawnTick);

/**
 * The world state of a view. `sees(x, y)`: does the team see that point now (the drawn fog field)? `memory` carries
 * the camps' last known state from one view to the next.
 */
base::Ref<WorldState> worldStateFromView(base::Ref<sim::PlayerView> view, base::Ref<sim::MapData> map, base::Ref<CampMemory> memory, CampRules rules,
                                         base::Fn<bool(double x, double y)> sees, base::Opt<base::Array<base::Ref<ListedCamp>>> listed = base::none);

// ---------------------------------------------------------------------------------------------------------------
// Announcements

CL_ENUM(AnnouncementObjective, relay, wrecker);

CL_ENUM(AnnouncementChange, captured, spawned, taken);

struct AnnouncementAt {
  double x;
  double y;
};
CL_FIELDS(AnnouncementAt, x, y);

struct AnnouncementSounds {
  std::string id;
  base::Opt<double> x = base::none;
  base::Opt<double> y = base::none;
};
CL_FIELDS(AnnouncementSounds, id, x, y);

struct Announcement {
  /** One line for the HUD banner. */
  std::string text;
  /** Colour of the banner: the team it is about, null for neutral (cool white). */
  base::Null<sim::TeamName> team;
  AnnouncementObjective objective;
  AnnouncementChange change;
  /** Where the minimap pings: the objective, or the lane the mech goes to. */
  base::Ref<AnnouncementAt> at;
  base::Null<std::string> lane;
  /**
   * Its sounds: the map ping for everybody (the sound list has no Relay, Wrecker-up or mech sound of its own), and
   * for the Wrecker standing up a heavy step at the pit (placed: heard where the camera is near).
   */
  base::Array<base::Ref<AnnouncementSounds>> sounds;
};
CL_FIELDS(Announcement, text, team, objective, change, at, lane, sounds);

/**
 * The public objective events of a view as announcements (pure). Only `objective` events count: the core sends
 * them to both teams (who holds the Relay, that the Wrecker stands, who took it and where its mech goes); a capture
 * in progress, a fight at the Wrecker or a buff changing hands are never announced.
 */
base::Array<base::Ref<Announcement>> announcementsOf(base::Array<sim::ViewEvent> events, sim::TeamName myTeam, base::Ref<sim::MapData> map);

// ---------------------------------------------------------------------------------------------------------------
// The minimap's objective marks

CL_ENUM(MinimapMarkTag, relay, wrecker, pickup, mech);

struct MinimapMarkRelay {
  MinimapMarkTag kind = MinimapMarkTag::relay;
  double x;
  double y;
  base::Null<sim::TeamName> owner;
  bool locked;
  base::Null<sim::TeamName> capturing;
  base::Null<double> progress;
  base::Null<double> opensIn;
};
CL_FIELDS(MinimapMarkRelay, kind, x, y, owner, locked, capturing, progress, opensIn);
CL_TAG(MinimapMarkRelay, kind);

struct MinimapMarkWrecker {
  MinimapMarkTag kind = MinimapMarkTag::wrecker;
  double x;
  double y;
  bool up;
  bool fighting;
  base::Null<double> returnsIn;
};
CL_FIELDS(MinimapMarkWrecker, kind, x, y, up, fighting, returnsIn);
CL_TAG(MinimapMarkWrecker, kind);

struct MinimapMarkPickup {
  MinimapMarkTag kind = MinimapMarkTag::pickup;
  double x;
  double y;
  std::string buff;
  bool dropped;
};
CL_FIELDS(MinimapMarkPickup, kind, x, y, buff, dropped);
CL_TAG(MinimapMarkPickup, kind);

struct MinimapMarkMech {
  MinimapMarkTag kind = MinimapMarkTag::mech;
  double x;
  double y;
  sim::TeamName team;
};
CL_FIELDS(MinimapMarkMech, kind, x, y, team);
CL_TAG(MinimapMarkMech, kind);

using MinimapMark = base::Union<MinimapMarkRelay, MinimapMarkWrecker, MinimapMarkPickup, MinimapMarkMech>;

/** What the minimap draws for the objectives, from the world state (pure; seconds from ticks). */
base::Array<MinimapMark> minimapMarks(base::Ref<WorldState> state, double tickRate);

/** "1:05", "0:09": a countdown in minutes and seconds (rounded up, never negative). */
std::string clockOf(double ticks, double tickRate);

}  // namespace cl::client
