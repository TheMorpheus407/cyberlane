// View data types: everything bots and clients receive in a snapshot. Plain data with team-scoped aliases.
#pragma once

#include <string>

#include "base/base.h"
#include "sim/content/data.h"
#include "sim/programs/types.h"
#include "sim/systems/events.h"

namespace cl::sim {

CL_ENUM(ViewTeam, A, B, N);

/** M3: a status on a visible unit. */
struct EffectView {
  /** slow, haste, stun, root, airborne, buff, debuff, shield, dot, hot, stack, reveal, empower. */
  std::string kind;
  /** buff, debuff: the stat. stack: the stack's name. Otherwise "". */
  std::string name;
  /** Slow or haste share, stat amount, shield left, stack count, attacks left. */
  double value;
  /** Ticks until it ends; null for a status without an end (always-on passives, toggles). */
  base::Null<double> ticksLeft;
  /** True if it was put there by the other team than the unit's own. */
  bool hostile;
};
CL_FIELDS(EffectView, kind, name, value, ticksLeft, hostile);

CL_ENUM(CastingViewKind, windup, channel);

/** M3: a wind-up or a channel in progress on a visible Operative. */
struct CastingView {
  /** Program id from the caster's public build. */
  std::string program;
  CastingViewKind kind;
  double ticksLeft;
  /** Aim point of an aimed cast; null for casts on units (the unit's position is not given away) and unaimed ones. */
  base::Null<double> x;
  base::Null<double> y;
};
CL_FIELDS(CastingView, program, kind, ticksLeft, x, y);

/** M5: a camp buff on a visible Operative, or the buff a visible pickup holds. */
struct BuffView {
  /** ESCORT, BITE or OVERCLOCK. */
  std::string name;
  /** Operative: ticks until the buff ends. Pickup: ticks the buff would last on whoever collects it now. */
  double ticksLeft;
};
CL_FIELDS(BuffView, name, ticksLeft);

CL_ENUM(ObjectiveViewType, relay, wrecker);

/**
 * M5: the Relay or the Wrecker. All objectives of the map are listed for both teams. What the game announces is
 * public and always present; what happens at the objective (a capture in progress) is known only while seen.
 * Integrity and target of the Wrecker are those of its entity in `entities`, while your team sees it.
 */
struct ObjectiveView {
  /** Id on the map. */
  std::string id;
  ObjectiveViewType type;
  double x;
  double y;
  double radius;
  /** Handle of its entity (both teams have one from the start: the map is public). Attack commands on the Wrecker name it. */
  double entityId;
  /** Whether your team sees it right now. */
  bool visible;
  /** Public. Relay: the rules are in force (the match time has passed its start). Wrecker: it stands in its pit. */
  bool up;
  /** Public. Relay: the team that holds it. Wrecker: the team that took it last. Null: nobody (yet). */
  base::Null<TeamName> owner;
  /** Public, Relay: tick until which it cannot be captured; null when it can. */
  base::Null<double> lockedUntilTick;
  /** Relay: metres around it within which an Operative counts for a capture; 0 for the Wrecker. */
  double captureRadius;
  /** Relay, only while visible: the team whose capture is in progress, and its progress from 0 to 1. Else null. */
  base::Null<TeamName> capturingTeam;
  base::Null<double> captureProgress;
  /** Public, Wrecker: tick at which it stands in its pit again; null while it is up. */
  base::Null<double> respawnTick;
  /** Public, Wrecker: the lane the mech of the last take was sent to. */
  base::Null<std::string> lane;
};
CL_FIELDS(ObjectiveView, id, type, x, y, radius, entityId, visible, up, owner, lockedUntilTick, captureRadius, capturingTeam, captureProgress,
          respawnTick, lane);

CL_ENUM(EntityViewKind, operative, drone, neutral, projectile, pickup, sensor);

struct EntityView {
  double id;
  /** M5 adds "sensor": a Sensor of the ESCORT buff or wld.sensor / vis.remote_view. */
  EntityViewKind kind;
  std::string subtype;
  ViewTeam team;
  double x;
  double y;
  double radius;
  double integrity;
  double maxIntegrity;
  /** Seat of the player for Operatives, otherwise -1. */
  double seat;
  /** Lane id for Drones, otherwise null. */
  base::Null<std::string> lane;
  /** What the unit is attacking, if you can see that target. Always null for enemy Operatives. */
  base::Null<double> targetId;
  /** Projectiles: who fired it, if you can see the attacker. Sensors (M5): the Operative they circle, if you see it. */
  base::Null<double> sourceId;
  /** Cannot be attacked or affected: the Relay (it is held by standing at it), or an objective switched off in the data. */
  bool inert;
  // ---- M3
  /** Sum of the unit's shields. */
  double shield;
  /** Current movement speed in metres per second (0 for things that do not walk). */
  double moveSpeed;
  /** Statuses on the unit. */
  base::Array<base::Ref<EffectView>> effects;
  /** Cannot act (stunned, knocked up, being pushed) / cannot walk (also rooted). */
  bool disabled;
  bool rooted;
  /** Operatives: wind-up or channel in progress, else null. */
  base::Null<base::Ref<CastingView>> casting;
  /** Projectiles of subtype "program": velocity in metres per second and metres left to fly; else 0. */
  double vx;
  double vy;
  double rangeLeft;
  /** Projectiles and zones: id of the Program behind it, if you can see its owner; else null. */
  base::Null<std::string> program;
  // ---- M2/M3 merge
  /**
   * Own team's units only: radius in metres within which this unit is a vision source of the team (the core sees
   * from its centre with line of sight over walls; cover is seen only from inside). 0 for every other unit.
   */
  double vision;
  /**
   * Own team's Operatives only: concealed from the other team right now (in cover, smoke or stealth, not exposed by
   * an attack or cast, and seen by no enemy source). False for every other unit (spec v3 section 7, concealment).
   */
  bool hidden;
  // ---- M5
  /** Operatives: the camp buffs it holds. Pickups: the one buff it holds. Otherwise empty. */
  base::Array<base::Ref<BuffView>> buffs;
  /** Pickups: ticks until it disappears. Otherwise 0. */
  double expiresIn;
  /**
   * Own team's vision sources only: this source also sees into every cover patch and reveals hidden traps within
   * its whole radius (Sensors). A client that draws the fog passes the target's cover patch as the source's.
   */
  bool detects;
  /**
   * Operatives: normalized weapon-charge progress from 0 to 1 for own team, and strictly binary primed state
   * (0 or 1) for visible enemies. Always 0 for non-Operatives and disguised enemies.
   */
  double attackCharge;
};
CL_FIELDS(EntityView, id, kind, subtype, team, x, y, radius, integrity, maxIntegrity, seat, lane, targetId, sourceId, inert, shield, moveSpeed,
          effects, disabled, rooted, casting, vx, vy, rangeLeft, program, vision, hidden, buffs, expiresIn, detects, attackCharge);
CL_JSON_ORDER(EntityView, buffs, expiresIn, detects, attackCharge);

CL_ENUM(ZoneViewKind, zone, telegraph, trap, barrier, portal, wall, pickup, smoke, brush, time_stop);
CL_ENUM(ZoneViewStopsMove, none, all, enemy);
CL_ENUM(ZoneViewStopsShots, none, all, enemy);

/** M3: an area on the ground. `telegraph` is a delayed hit that has not landed yet. */
struct ZoneView {
  double id;
  ZoneViewKind kind;
  ViewTeam team;
  double x;
  double y;
  double radius;
  /** Ticks until it ends (telegraph: until it hits); null for an aura without an end. */
  base::Null<double> ticksLeft;
  /** Follows its owner (an aura). */
  bool follows;
  /**
   * Whose movement and whose projectiles the object stops: "none", "all" or "enemy" (the teams other than
   * `team`). Walls and Enclosures carry what their owner bought, a projectile barrier stops enemy projectiles,
   * every other zone stops nothing.
   */
  ZoneViewStopsMove stopsMove;
  ZoneViewStopsShots stopsShots;
  base::Null<double> sourceId;
  base::Null<std::string> program;
};
CL_FIELDS(ZoneView, id, kind, team, x, y, radius, ticksLeft, follows, stopsMove, stopsShots, sourceId, program);

CL_ENUM(StructureViewStatus, up, down, destroyed);

struct StructureView {
  double id;
  std::string mapId;
  TeamName team;
  std::string kind;
  base::Null<std::string> lane;
  double x;
  double y;
  double radius;
  double attackRange;
  /** Public: "up", "down" (a Gate that will recharge) or "destroyed". */
  StructureViewStatus status;
  /** Public: whether it can be damaged right now. */
  bool vulnerable;
  /** Public: tick at which a downed Gate comes back, else null. */
  base::Null<double> backOnlineTick;
  /** Whether your team sees it right now. Integrity is known only then. */
  bool visible;
  base::Null<double> integrity;
  double maxIntegrity;
  base::Null<double> targetId;
  /** M2/M3 merge: own team's standing structures only: vision radius as a source of the team; else 0. */
  double vision;
};
CL_FIELDS(StructureView, id, mapId, team, kind, lane, x, y, radius, attackRange, status, vulnerable, backOnlineTick, visible, integrity, maxIntegrity,
          targetId, vision);

/** A build as views show it. M3 adds `programs`. */
struct BuildView {
  base::Record<double> augments;
  /** M3: the Program definitions, normalised (defaults filled in). The objects are frozen. */
  base::Array<base::Ref<ProgramDef>> programs;
};
CL_FIELDS(BuildView, augments, programs);

/** M3: run-time state of one Program. Known to the owner and to the owner's team. */
struct ProgramStateView {
  /** Temporary definition in this slot, visible only to its owner. */
  base::Opt<base::Null<base::Ref<ProgramDef>>> borrowed = base::none;
  /** Exclusive tick when this Program may be sold again, visible only to its owner. */
  base::Opt<double> sellLockedUntil = base::none;
  std::string id;
  double charges;
  double maxCharges;
  /** Progress toward the next charge, 0 to 1. */
  double fill;
  /** Recast: number of the stage that can be cast next (0 = none pending) and the ticks left to do it. */
  double stage;
  double stageTicksLeft;
  /** Toggle: currently on. */
  bool on;
};
CL_FIELDS(ProgramStateView, borrowed, sellLockedUntil, id, charges, maxCharges, fill, stage, stageTicksLeft, on);
CL_JSON_ORDER(ProgramStateView, id, charges, maxCharges, fill, stage, stageTicksLeft, on, borrowed, sellLockedUntil);

struct PlayerInfo {
  double seat;
  TeamName team;
  /** Handle of the player's Operative. */
  double entityId;
  double kills;
  double deaths;
  double assists;
  /** Purchases are public (v2 section 42). */
  base::Ref<BuildView> build;
  /** Allies only during play, public once the match ends. */
  base::Null<double> credits;
  base::Null<double> lastHits;
  // Life state and respawn time stay private after the match.
  base::Null<bool> alive;
  base::Null<double> respawnTick;
  // ---- M3
  /** Public: P(E) of the equipped build in Credits, without reservations. */
  double buildPrice;
  /** Allies only: charges and recast state; null for enemies. */
  base::Null<base::Array<base::Ref<ProgramStateView>>> programs;
};
CL_FIELDS(PlayerInfo, seat, team, entityId, kills, deaths, assists, build, credits, lastHits, alive, respawnTick, buildPrice, programs);

CL_ENUM(SelfViewOrder, none, move, attack);
struct SelfViewAttackMove {
  double x;
  double y;
};
CL_FIELDS(SelfViewAttackMove, x, y);

struct SelfView {
  double id;
  double seat;
  TeamName team;
  double x;
  double y;
  double radius;
  bool alive;
  double integrity;
  double maxIntegrity;
  double credits;
  base::Ref<BuildView> build;
  double attackDamage;
  double attackRange;
  /** Ticks between attacks, and ticks until the next attack is ready. */
  double attackCooldown;
  double attackReadyIn;
  /** Metres per second. */
  double moveSpeed;
  double visionRange;
  double plating;
  double firewall;
  bool inBase;
  bool inCover;
  /** Concealed from the other team right now (the same rule as `EntityView.hidden`). */
  bool hidden;
  /** True if a commit would currently be accepted (in the own base or dead). */
  bool canShop;
  /** Ticks until respawn; 0 while alive. */
  double respawnIn;
  SelfViewOrder order;
  base::Null<double> targetId;
  bool moving;
  // ---- M3
  double bandwidth;
  double maxBandwidth;
  double energy;
  double maxEnergy;
  double compute;
  double shield;
  base::Array<base::Ref<EffectView>> effects;
  bool disabled;
  bool rooted;
  base::Null<base::Ref<CastingView>> casting;
  base::Array<base::Ref<ProgramStateView>> programs;
  /** Build revision: a commit can be bound to it (see the `commit` command). */
  double revision;
  /** P(E) of the equipped build in Credits, without reservations. */
  double buildPrice;
  // ---- M2/M3 merge
  /** The remaining route of the own Operative as flat x, y pairs, the next waypoint first; empty while it stands. */
  base::Array<double> route;
  /** The point an attack-move walks to while one is in progress, else null. */
  base::Null<base::Ref<SelfViewAttackMove>> attackMove;
  // ---- M5
  /** The camp buffs you hold. */
  base::Array<base::Ref<BuffView>> buffs;
  /** Integrity regenerated per second. */
  double regen;
  /** Bandwidth regenerated per second. */
  double bandwidthRegen;
  /** Energy regenerated per second. */
  double energyRegen;
  /** Basic-attack projectile speed in metres per second (0 for instant melee hits). */
  double projectileSpeed;
  /** Control resilience in percentage points (0..50): shortens reducible CC durations. */
  double resilience;
  /** Deterministic critical strike chance on basic attacks in percentage points (0..100). */
  double critChance;
  /** Body-stat lifesteal share in percentage points (0..30). */
  double lifesteal;
  /** Plating penetration for Kinetic damage in percentage points (0..45). */
  double kineticPen;
  /** Firewall penetration for Tech damage in percentage points (0..45). */
  double techPen;
  /** Outgoing heal and shield amplification in percentage points (0..60). */
  double healPower;
  /** Body-stat Program recharge haste in percentage points (0..60). */
  double rechargeHaste;
};
CL_FIELDS(SelfView, id, seat, team, x, y, radius, alive, integrity, maxIntegrity, credits, build, attackDamage, attackRange, attackCooldown,
          attackReadyIn, moveSpeed, visionRange, plating, firewall, inBase, inCover, hidden, canShop, respawnIn, order, targetId, moving, bandwidth,
          maxBandwidth, energy, maxEnergy, compute, shield, effects, disabled, rooted, casting, programs, revision, buildPrice, route, attackMove,
          buffs, regen, bandwidthRegen, energyRegen, projectileSpeed, resilience, critChance, lifesteal, kineticPen, techPen, healPower,
          rechargeHaste);

CL_ENUM(TeamViewWinner, A, B, draw);

struct TeamView {
  double tick;
  double window;
  double timeSeconds;
  TeamName team;
  /** Null while the match runs. */
  base::Null<TeamViewWinner> winner;
  base::Array<base::Ref<PlayerInfo>> players;
  /** Everything except structures and zones that the team sees right now, its own units included. */
  base::Array<base::Ref<EntityView>> entities;
  /** All structures of the map; their public state is always present. */
  base::Array<base::Ref<StructureView>> structures;
  /** What the team perceived during the window that just ended. */
  base::Array<ViewEvent> events;
  /** M3: zones, telegraphs and traps the team sees right now, its own included. */
  base::Array<base::Ref<ZoneView>> zones;
  /** M5: the Relay and the Wrecker, in map order; empty on a map without them. */
  base::Array<base::Ref<ObjectiveView>> objectives;
};
CL_FIELDS(TeamView, tick, window, timeSeconds, team, winner, players, entities, structures, events, zones, objectives);

struct PlayerView : TeamView {
  double seat;
  base::Ref<SelfView> self;
};
CL_FIELDS_EXTENDS(PlayerView, TeamView, seat, self);

}  // namespace cl::sim
