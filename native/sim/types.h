// World state of the rules core. Everything mutable in a match hangs off `World`.
#pragma once

#include <string>

#include "base/base.h"
#include "sim/content/data.h"
#include "sim/programs/runtimeTypes.h"
#include "sim/systems/events.h"
#include "sim/world/pathfind.h"

namespace cl::sim {

struct SpatialIndex;
struct CommandEnvelope;
struct CompiledProgram;
struct ProgramDef;
CL_ENUM_DECLARED(UptimeBucket);

struct DamageInstance;
struct HeldBuff;

inline constexpr double TEAM_A = 0;
inline constexpr double TEAM_B = 1;
inline constexpr double TEAM_NEUTRAL = 2;
/** 0 = team A, 1 = team B, 2 = neutral. */
using Team = double;

CL_ENUM(EntityKind, operative, drone, structure, neutral, projectile, pickup, zone, sensor);

// Control flags of a unit, derived from its statuses (programs/status.ts).
inline constexpr double CC_STUN = 1;
inline constexpr double CC_ROOT = 2;
inline constexpr double CC_AIRBORNE = 4;
inline constexpr double CC_TAUNT = 32;
inline constexpr double CC_FEAR = 64;
inline constexpr double CC_CHARM = 128;
inline constexpr double CC_BLIND = 256;
inline constexpr double CC_DISARM = 512;
inline constexpr double CC_SLEEP = 1024;
inline constexpr double CC_SUPPRESS = 2048;
inline constexpr double CC_GROUND = 4096;
inline constexpr double CC_POLYMORPH = 8192;
inline constexpr double CC_BREAK = 16384;
/** Any of these keeps a unit from acting at all. */
inline const double CC_HARD = base::bitOr(base::bitOr(base::bitOr(CC_STUN, CC_AIRBORNE), CC_SLEEP), CC_SUPPRESS);
/** Any of these stops basic attacks (taunt still forces attacks on the taunter). */
inline const double CC_NO_ATTACK = base::bitOr(base::bitOr(base::bitOr(base::bitOr(CC_HARD, CC_DISARM), CC_FEAR), CC_CHARM), CC_POLYMORPH);
/** Any of these prevents casting normal Programs. */
inline const double CC_NO_CAST = base::bitOr(base::bitOr(base::bitOr(base::bitOr(CC_HARD, CC_TAUNT), CC_FEAR), CC_CHARM), CC_POLYMORPH);
/** Forced-movement controls that override player orders. */
inline const double CC_FORCED = base::bitOr(base::bitOr(CC_TAUNT, CC_FEAR), CC_CHARM);

// Protective flags of a unit, derived from its statuses (programs/status.ts).
inline constexpr double PROT_SPELL_SHIELD = 1;
inline constexpr double PROT_STASIS = 2;
inline constexpr double PROT_INVULNERABLE = 4;
inline constexpr double PROT_UNTARGETABLE = 8;
inline constexpr double PROT_EVASION = 16;
inline constexpr double PROT_HEALTH_FLOOR = 32;
inline constexpr double PROT_CC_IMMUNE = 64;

// Kinds of displacement. A dash and a push stop at walls, a leap passes them.
inline constexpr double DISP_NONE = 0;
inline constexpr double DISP_DASH = 1;
inline constexpr double DISP_LEAP = 2;
inline constexpr double DISP_PUSH = 3;

/** What produced a damage instance; kept apart from the damage type (v2 section 11). */
CL_ENUM(SourceKind, basicAttack, program, daemon, dot, summon, reflect, world, structure, drone, neutral);

inline constexpr double ORDER_NONE = 0;
inline constexpr double ORDER_MOVE = 1;
inline constexpr double ORDER_ATTACK = 2;

/**
 * One flat record for every entity kind, so that all entities share a shape. Fields that do not apply to a kind
 * keep their neutral value. Distances are metres, durations ticks, speeds metres per tick.
 */
struct Entity {
  double id;
  EntityKind kind;
  /** drone: melee|ranged|siege; structure: outer|middle|gate|core; neutral: camp type or objective; pickup: buff. */
  std::string subtype;
  Team team;
  double x;
  double y;
  double radius;
  /** False while dead, down or waiting to respawn. */
  bool alive;
  /** Dropped from the entity list at the end of the tick. */
  bool removed;
  /** Per-team handle under which this entity appears in views; 0 until that team has seen it. */
  base::Array<double> alias;
  /** Dedicated per-team handle shown to enemies while vis.disguise hides the entity's true identity; 0 when inactive. */
  base::Array<double> disguiseAlias;
  /** Bit t is set while team t sees this entity (own entities are always seen by their team). */
  double seenBy;
  /** Cover patch the entity stands in, or -1. */
  double coverId;

  double hp;
  double maxHp;
  double regen;
  double plating;
  double firewall;
  /** Control resilience in percentage points (0..50): shortens reducible CC durations. */
  double resilience;
  /** Structures: may currently be damaged. Always true for other kinds. */
  bool vulnerable;
  /** Cannot be attacked or affected: the Relay (it is held, not fought), and objectives switched off in the data. */
  bool inert;

  double speed;
  /** Remaining path as flat x, y pairs; pathIdx points at the next pair. */
  base::Array<double> path;
  double pathIdx;
  double goalX;
  double goalY;
  double stuck;
  double prevX;
  double prevY;
  /** Scratch of the separation step; zero outside it. */
  double pushX;
  double pushY;
  /** Unit facing direction (unit vector), updated on movement, attacks and casts. */
  double facingX;
  double facingY;

  double atkDamage;
  DamageType atkType;
  double atkRange;
  double atkCooldown;
  double atkReadyTick;
  /** Operatives: the target of the basic attack that has started and is released at `atkReadyTick` (systems/swing.ts), or 0. */
  double swingTarget;
  double projSpeed;
  double targetId;
  double vision;
  /** Next tick at which the unit looks for a target. */
  double thinkTick;

  // operative
  double seat;
  double order;
  bool allowOwn;
  /** The attack order came with `keep`: when its target is gone the Operative stays in attack mode (orders.ts). */
  bool keepAttacking;
  /**
   * Attack-move in progress: walk to (amX, amY), attack enemies that come into attack range on the way, and walk
   * on when the target is gone. `order` says which of the two it is doing right now.
   */
  bool amActive;
  double amX;
  double amY;
  /** The player ordered `stop`: the Operative takes no target by itself until its next movement or attack order (orders.ts). */
  bool hold;
  /** The attack order's target was taken by the Operative itself (standing guard or attack mode), not named by a command. */
  bool selfTarget;
  /**
   * Standing guard (orders.ts): the place the Operative stands at since its last order ended. A target it takes by
   * itself is followed only the leash from there. `guardPlaced` is false until the place is noted.
   */
  bool guardPlaced;
  double guardX;
  double guardY;
  /** The Operative takes no target by itself before this tick (after a gap closer of its own, programs/move.ts). */
  double guardTick;
  /** Sequence numbers of the command that gave the standing order and of the latest accepted cast (programs/move.ts). */
  double orderSeq;
  double castSeq;
  double respawnTick;
  double chaseTick;
  /** Where the attack target stood when the chase route was last planned. */
  double chaseX;
  double chaseY;

  // drone
  double lane;
  double routeIdx;
  bool prefersStructures;
  double reward;

  // structure
  double tier;
  /** Tick at which a downed Gate comes back, or -1. */
  double restoreTick;
  /**
   * Towers: an enemy Operative that attacked an allied one in range. Lane Drones: the same, until `aggroUntil`
   * (droneAggro.ts). Operatives: the enemy unit that damaged it last, answered until `aggroUntil` (orders.ts).
   */
  double aggroId;
  double aggroUntil;

  // neutral
  double campId;
  double homeX;
  double homeY;

  // projectile: the entity that fired it and the damage it carries
  double srcId;
  base::Null<base::Ref<DamageInstance>> payload;
  // pickup: the tick it disappears, the tick its buff ends (0 = a fresh drop that grants the full duration),
  // and the team it came from (camp: the team that cleared it; drop: the team of the dead holder; -1 unknown).
  double expireTick;
  double buffUntil;
  double originTeam;

  /** Set when Integrity reaches zero within a tick; resolved in the death step. */
  base::Null<base::Ref<DamageInstance>> killer;

  // ---- Programs (M3). The fields above that statuses can change (speed, atkDamage, atkCooldown, plating,
  // firewall, regen) hold the current value; the base* fields hold the value without statuses.
  double baseSpeed;
  double baseAtkDamage;
  /** Attacks per second without statuses. */
  double baseAps;
  double basePlating;
  double baseFirewall;
  double baseRegen;
  double baseCompute;
  /** Scaling stat of Programs, current value. */
  double compute;
  /** Bandwidth and Energy: current, maximum, regeneration per tick. */
  double bw;
  double bwMax;
  double bwRegen;
  double en;
  double enMax;
  double enRegen;
  /** CC_* flags from the unit's statuses. */
  double cc;
  /** PROT_* flags from the unit's protective statuses. */
  double prot;
  /** Post-mitigation Kinetic/Tech damage reduction share (0..0.8) and flat reduction per hit. */
  double dmgRedPct;
  double dmgRedFlat;
  /** Minimum Integrity fraction (0..0.5) enforced while PROT_HEALTH_FLOOR is set. */
  double hpFloor;
  /** Healing reduction share (0..0.85) from st.heal_reduction statuses. */
  double healCut;
  /** Stealth state: 0 = visible, 1 = camouflage (detected within stealthRadius), 2 = full stealth (true sight only). */
  double stealth;
  /** Camouflage detection radius in metres. */
  double stealthRadius;
  /** True-sight radius in metres from vis.true_sight (0 = none). */
  double trueSight;
  /** Disguised Drone subtype shown to enemies while vis.disguise is active ("" = none). */
  std::string disguise;
  /** True for Program-created summons (decoy, turret, pet, clone). */
  bool isSummon;
  /** True while mob.terrain_pass lets the unit walk through walls and bodies. */
  bool terrainPass;
  /** Rolling-window uptime intervals (flat [start, end, ...] tick pairs) per protected bucket. */
  base::Record<base::Array<double>, UptimeBucket> uptime;
  /** Operatives: recent (tick, x, y, hp) ring buffer recorded every 0.5 s for def.rewind (flat quadruples). */
  base::Array<double> history;
  /** Sum of the unit's shields. */
  double shield;
  /** Number of statuses on the unit. */
  double statusCount;
  /** Bit t: revealed to team t by a status, whatever the fog says. */
  double revealed;
  /**
   * Operatives: the tick until which cover does not hide the unit, because it attacked or cast (spec v3 section 7,
   * concealment), inclusive. -1 when it never acted.
   */
  double exposedUntil;
  /** A vision source that also sees into cover and reveals hidden traps within its radius (Sensors of ESCORT). */
  bool detects;
  /** Shares added by statuses (st.boost): to Bandwidth and Energy regeneration, and to every recharge gain. */
  double resBoost;
  double rechargeBoost;
  /** Post-mitigation lifesteal shares derived from def.lifesteal statuses, by damage source kind. */
  double lifestealAtk;
  double lifestealProg;
  double lifestealDaemon;
  double lifestealDot;
  /** Body-stat lifesteal share (0..0.30), before per-source and Drone factors. */
  double baseLifesteal;
  /** Deterministic basic-attack critical strike chance (0..1) and cadence accumulator. */
  double critChance;
  double critAcc;
  /** Fraction of enemy Plating ignored by Kinetic damage (0..0.45). */
  double kineticPen;
  /** Fraction of enemy Firewall ignored by Tech damage (0..0.45). */
  double techPen;
  /** Outgoing def.heal and def.shield amplification share (0..0.60). */
  double healPower;
  /** Body-stat Program recharge speed bonus share (0..0.60), added to rechargeBoost. */
  double baseRechargeHaste;
  /** The unit neither moves nor attacks before this tick (wind-up of a cast, a channel). */
  double busyUntil;
  /** Displacement in progress: ticks left, metres per tick, DISP_* kind. */
  double dispTicks;
  double dispVX;
  double dispVY;
  double dispKind;
  /** Metres walked on its own feet in the current tick. */
  double walked;
  /** Tick of the last damage taken (-1 = never) and the tick since which the unit has not moved. */
  double hurtTick;
  double stillSince;
  /** Operatives: tick until which the sortie out of the own base makes them faster (0 = not on a sortie). */
  double sortieUntil;
  /** Tick of the last (re)spawn, and the tick since which the unit has been in its current cover patch. */
  double aliveSince;
  double coverSince;
  /** Program projectile or zone carried by this entity, else null. */
  base::Null<ProgObject> obj;
};
CL_FIELDS(Entity, id, kind, subtype, team, x, y, radius, alive, removed, alias, disguiseAlias, seenBy, coverId, hp, maxHp, regen, plating, firewall,
          resilience, vulnerable, inert, speed, path, pathIdx, goalX, goalY, stuck, prevX, prevY, pushX, pushY, facingX, facingY, atkDamage, atkType,
          atkRange, atkCooldown, atkReadyTick, swingTarget, projSpeed, targetId, vision, thinkTick, seat, order, allowOwn, keepAttacking, amActive,
          amX, amY, hold, selfTarget, guardPlaced, guardX, guardY, guardTick, orderSeq, castSeq, respawnTick, chaseTick, chaseX, chaseY, lane,
          routeIdx, prefersStructures, reward, tier, restoreTick, aggroId, aggroUntil, campId, homeX, homeY, srcId, payload, expireTick, buffUntil,
          originTeam, killer, baseSpeed, baseAtkDamage, baseAps, basePlating, baseFirewall, baseRegen, baseCompute, compute, bw, bwMax, bwRegen, en,
          enMax, enRegen, cc, prot, dmgRedPct, dmgRedFlat, hpFloor, healCut, stealth, stealthRadius, trueSight, disguise, isSummon, terrainPass,
          uptime, history, shield, statusCount, revealed, exposedUntil, detects, resBoost, rechargeBoost, lifestealAtk, lifestealProg,
          lifestealDaemon, lifestealDot, baseLifesteal, critChance, critAcc, kineticPen, techPen, healPower, baseRechargeHaste, busyUntil, dispTicks,
          dispVX, dispVY, dispKind, walked, hurtTick, stillSince, sortieUntil, aliveSince, coverSince, obj);

struct DamageInstanceRiders {
  base::Ref<Exec> exec;
  double node;
};
CL_FIELDS(DamageInstanceRiders, exec, node);

/** One instance of damage on its way to a target. Carries its origin for rewards, triggers and the death recap. */
struct DamageInstance {
  double targetId;
  double amount;
  DamageType type;
  SourceKind sourceKind;
  /** Entity that caused the damage (the attacker, not the projectile). */
  double attackerId;
  Team attackerTeam;
  /** Seat of the owning player, or -1. */
  double attackerSeat;
  /** Program that produced the damage; null for basic attacks. */
  base::Null<std::string> programId;
  double tick;
  /**
   * Lineage of Program damage: the execution it belongs to and the node that dealt it. Together with
   * `attackerSeat` and `programId` this names owner, Program and the chain of blocks (programs/lineage.ts).
   */
  base::Opt<base::Null<base::Ref<Exec>>> exec = base::none;
  base::Opt<double> node = base::none;
  /** A direct hit (not a tick of damage over time): counts for recharge sources and on-hit Daemons. */
  base::Opt<bool> directHit = base::none;
  /** True for detonation damage from dmg.echo so it never recursively feeds another echo mark. */
  base::Opt<bool> fromEcho = base::none;
  /** True for basic attacks forced onto an ally by cc.forced_attack (no lifesteal or on-hit Daemons; kill credit goes to caster). */
  base::Opt<bool> forcedRedirect = base::none;
  /** This basic attack consumed a critical strike from the attacker's cadence. */
  base::Opt<bool> critical = base::none;
  /** Effects that ride on a basic attack (del.attack) and resolve on its target when it lands. */
  base::Opt<base::Array<base::Ref<DamageInstanceRiders>>> riders = base::none;
};
CL_FIELDS(DamageInstance, targetId, amount, type, sourceKind, attackerId, attackerTeam, attackerSeat, programId, tick, exec, node, directHit,
          fromEcho, forcedRedirect, critical, riders);

struct Build {
  /** Augment id to purchased level. */
  base::Record<double> augments;
  /** Program definitions, in the player's order. Ids are unique within the build. */
  base::Array<base::Ref<ProgramDef>> programs;
};
CL_FIELDS(Build, augments, programs);

struct PlayerUsedLocks {
  base::Ref<CompiledProgram> prog;
  double until;
  base::Record<double> augments;
};
CL_FIELDS(PlayerUsedLocks, prog, until, augments);

struct PlayerCopy {
  base::Ref<CompiledProgram> source;
  base::Ref<CompiledProgram> rawProg;
  double budget;
  base::Ref<ProgramState> state;
  double until;
};
CL_FIELDS(PlayerCopy, source, rawProg, budget, state, until);

struct Player {
  double seat;
  double team;
  /** Index within the team; picks the spawn point. */
  double slot;
  double entityId;
  double credits;
  double earned;
  double spent;
  base::Ref<Build> build;
  double kills;
  double deaths;
  double assists;
  double lastHits;
  double denies;
  double campKills;
  /** Credits the Relay has paid this player (M5), for summaries. */
  double relayCredits;
  /** Tick of the last damage dealt to this player's Operative, by enemy seat; -1 when none this life. */
  base::Array<double> damagedAt;
  double nextSeq;

  // ---- Programs (M3)
  /** Run-time state of the equipped Programs, in build order. */
  base::Array<base::Ref<ProgramState>> programs;
  /** Counts the player's transactions. A quote names the revision it was made for. */
  double revision;
  /** P(E) of the equipped build without reservations: the public standing price. Updated by every transaction. */
  double price;
  /** Wind-up in progress, or null. */
  base::Null<base::Ref<CastState>> casting;
  /** Channel in progress, or null. */
  base::Null<base::Ref<ChannelState>> channel;
  /** Recently used Programs held under `credits.usedProgramLockSeconds` (empty when lock is 0). */
  base::Array<base::Ref<PlayerUsedLocks>> usedLocks;
  /** Last eligible Program release of this player actually seen by each opposing team (fog-safe for frm.copy). */
  base::Array<base::Opt<base::Ref<CompiledProgram>>> lastSeenCast;
  base::Opt<base::Ref<PlayerCopy>> copy = base::none;
  /**
   * Per-team handle exposed in PlayerInfo.entityId. It never changes: an illusion may carry it for a while (entity.h,
   * revealIllusion), and an illusion that begins or ends unseen must not show here.
   */
  base::Array<double> rosterAlias;
  /** Rolling 60 s window of [tick, actualHpLost, ...] credited toward rch.damage_taken (Structural Rule 1: Feedback). */
  base::Array<double> dmgRchHist;

  // ---- Objectives (M5)
  /** Buffs held, in the order they were collected. */
  base::Array<base::Ref<HeldBuff>> buffs;
  /** Run-time state of the Programs the buffs grant, in the order of `buffs`. Not part of the build or its price. */
  base::Array<base::Ref<ProgramState>> granted;
};
CL_FIELDS(Player, seat, team, slot, entityId, credits, earned, spent, build, kills, deaths, assists, lastHits, denies, campKills, relayCredits,
          damagedAt, nextSeq, programs, revision, price, casting, channel, usedLocks, lastSeenCast, copy, rosterAlias, dmgRchHist, buffs, granted);

/** A camp buff on an Operative: until when, and the Programs it grants. */
struct HeldBuff {
  std::string name;
  /** Tick at which it ends. */
  double until;
  base::Array<base::Ref<ProgramState>> states;
};
CL_FIELDS(HeldBuff, name, until, states);

/** The Relay (M5). `owner` and `lockedUntil` are public; the capture in progress is seen only at the Relay. */
struct RelayState {
  /** Entity of the mast, or 0 on a map without one. */
  double entityId;
  /** -1 while nobody holds it. */
  double owner;
  double lockedUntil;
  /** Team whose capture is in progress (-1: none) and its progress in ticks. */
  double capTeam;
  double capTicks;
};
CL_FIELDS(RelayState, entityId, owner, lockedUntil, capTeam, capTicks);

/** The Wrecker (M5). Everything here but `hitAt` and the target follows from public announcements. */
struct WreckerState {
  /** Entity of the neutral machine, or 0 on a map without one. */
  double entityId;
  /** Tick at which the neutral machine stands in its pit (again), or -1 while it is up. */
  double respawnTick;
  /** Team of the last take (-1: never), the lane its mech was sent to, the tick the mech sets off (-1: none pending). */
  double takenBy;
  double lane;
  double joinTick;
  /** Per seat: tick of that player's last damage to the neutral machine, -1 when none in this fight. */
  base::Array<double> hitAt;
  /** Next tick at which it looks for a new target. */
  double retargetTick;
};
CL_FIELDS(WreckerState, entityId, respawnTick, takenBy, lane, joinTick, hitAt, retargetTick);

struct TeamState {
  double nextAlias;
  /** Alias to entity id, for resolving command targets. */
  base::Map<double, double> entityOfAlias;
};
CL_FIELDS(TeamState, nextAlias, entityOfAlias);

struct LaneState {
  double wavesSpawned;
};
CL_FIELDS(LaneState, wavesSpawned);

struct CampState {
  /** Index into map.camps. */
  double def;
  base::Array<double> members;
  /** Tick at which the camp (re)spawns, or -1 while it is up. */
  double respawnTick;
};
CL_FIELDS(CampState, def, members, respawnTick);

inline constexpr double WINNER_NONE = -1;
inline constexpr double WINNER_DRAW = 2;

struct World {
  double tick;
  double seed;
  double nextId;
  base::Array<base::Ref<Entity>> entities;
  base::Map<double, base::Ref<Entity>> byId;
  /** Structure entities in map order. */
  base::Array<base::Ref<Entity>> structures;
  base::Array<base::Ref<Player>> players;
  base::Array<base::Ref<TeamState>> teams;
  base::Array<base::Ref<LaneState>> lanes;
  base::Array<base::Ref<CampState>> camps;
  base::Ref<RelayState> relay;
  base::Ref<WreckerState> wrecker;
  /** -1 while running, 0 or 1 for the winning team, 2 for a draw. */
  double winner;
  double endTick;

  base::Array<base::Ref<CommandEnvelope>> commandBuffer;
  base::Array<base::Ref<DamageInstance>> damageQueue;
  base::Array<base::Ref<Entity>> dying;

  // ---- Programs (M3)
  double nextExecId;
  double nextStatusId;
  /** Effects waiting to resolve in this tick, in order. Triggers append here; nothing recurses. */
  base::Array<base::Ref<FxEvent>> fxQueue;
  /** Effects scheduled for a later tick, ordered by tick and then by sequence number. */
  base::Array<base::Ref<FxEvent>> fxDelayed;
  double fxSeq;
  /** All statuses of all units, in creation order. */
  base::Array<base::Ref<Status>> statuses;
  /** Ids of units whose statuses changed since their stats were last derived. */
  base::Array<double> statusDirty;

  /** Authoritative events of the current window (server side: summaries, later the death recap). */
  base::Array<SimEvent> events;
  /** What each team may perceive of the current window. */
  base::Array<base::Array<ViewEvent>> teamEvents;
  /** Private events per seat (own Credits, rejected commands). */
  base::Array<base::Array<ViewEvent>> seatEvents;

  /** Derived data and scratch buffers; never hashed, rebuilt from the state above. */
  base::Ref<SpatialIndex> spatial;
  base::Ref<PathScratch> pathScratch;
  base::Array<base::Ref<Entity>> queryScratch;
  /** Live special-zone indices maintained on spawn/sweep so hot paths skip O(E) scans when empty. */
  base::Array<base::Ref<Entity>> barriers;
  base::Array<base::Ref<Entity>> tempWalls;
  base::Array<base::Ref<Entity>> smokes;
  base::Array<base::Ref<Entity>> brushes;
  /** Immediate effect count enqueued per seat since the last drain (enforces per-seat tick budget). */
  base::Array<double> seatFxQueued;
};
CL_FIELDS(World, tick, seed, nextId, entities, byId, structures, players, teams, lanes, camps, relay, wrecker, winner, endTick, commandBuffer,
          damageQueue, dying, nextExecId, nextStatusId, fxQueue, fxDelayed, fxSeq, statuses, statusDirty, events, teamEvents, seatEvents, spatial,
          pathScratch, queryScratch, barriers, tempWalls, smokes, brushes, seatFxQueued);

}  // namespace cl::sim
