// Runtime execution, status, world-object, and pricing interfaces for the Program system.
#pragma once

#include <string>

#include "base/base.h"
#include "sim/content/rules.h"

namespace cl::sim {

CL_ENUM_DECLARED(Stops);
struct Amount;
struct CNode;
struct CompiledProgram;

/** The causal root of everything one cast or one trigger sets off. Shared by all descendants. */
struct Activation {
  double id;
  /** Program id to number of re-entries used inside this causal chain (finite repetition, v2 section 32). */
  base::Record<double> used;
};
CL_FIELDS(Activation, id, used);

CL_ENUM(ExecKind, program, daemon);

/**
 * Execution context of one activation of one Program: who owns it, which definition was captured, and the
 * repetition counters that were fixed when it was triggered. Everything a Program creates points here, which is
 * how damage stays attributable after the owner died or rebuilt.
 */
struct Exec {
  double id;
  double seat;
  double team;
  double ownerId;
  base::Ref<CompiledProgram> prog;
  ExecKind kind;
  /** Created by an always-on passive or a toggle: its statuses and zones live until the Program is switched off. */
  bool standing;
  base::Ref<Activation> act;
  /** Augment levels snapshotted at activation time, reserved while any descendant of this execution lives. */
  base::Record<double> augments;
  /** The Program was granted by a rule (a camp buff), not bought: it is in no build and reserves no price. */
  base::Opt<bool> granted = base::none;
  /** Fired by trg.on_damage_taken: direct damage uses source kind "reflect" and never triggers damage-taken again. */
  base::Opt<bool> reflect = base::none;
  /** Hard expiry tick for executions spawned from a temporary borrowed copy (frm.copy); no descendant outlives this tick. */
  base::Opt<double> expiresAt = base::none;
  /** Original frm.copy Program that borrowed this execution, so the copy source stays reserved and sell-locked while descendants live. */
  base::Opt<base::Ref<CompiledProgram>> copySource = base::none;
};
CL_FIELDS(Exec, id, seat, team, ownerId, prog, kind, standing, act, augments, granted, reflect, expiresAt, copySource);

/** Where and on whom an effect resolves. Plain numbers, copied when it changes. */
struct FxCtx {
  /** Unit the effect applies to, or 0. */
  double targetId;
  /** Where this is happening. */
  double x;
  double y;
  /** Where the delivery came from (push and pull directions). */
  double sx;
  double sy;
  /** Aim point and unit direction of the cast. */
  double ax;
  double ay;
  double dx;
  double dy;
  /** Unit named by the cast command, or 0. */
  double aimId;
  /** Metres the delivering projectile had travelled when it hit. */
  double dist;
  /** Stacks handed over by a threshold or a consume. */
  double stacks;
  /** Multiplier from hit rules (falloff of a piercing shot, the way back of a returning one). */
  double mul;
  /** The definition itself chose the owner as target: self-inflicted drawbacks are legal. */
  bool self;
  /** Set for the direct children of an always-on passive or a toggle: what they create lasts until switched off. */
  bool hold;
};
CL_FIELDS(FxCtx, targetId, x, y, sx, sy, ax, ay, dx, dy, aimId, dist, stacks, mul, self, hold);

struct FxEvent {
  /** Tick at which it resolves. */
  double due;
  double seq;
  base::Ref<Exec> exec;
  double node;
  base::Ref<FxCtx> c;
};
CL_FIELDS(FxEvent, due, seq, exec, node, c);

CL_ENUM(StatusKind, slow, haste, stun, root, airborne, buff, debuff, shield, dot, hot, stack, reveal, empower, silence, vulnerable, lifesteal,
        fatigue, spell_shield, stasis, invulnerable, untargetable, damage_reduction, health_floor, evasion, cc_immune, taunt, forced_attack,
        commandeer, fear, charm, blind, disarm, sleep, suppress, ground, tether, polymorph, break_, heal_reduction, echo, stick, stealth, camouflage,
        true_sight, disguise, terrain_pass, return_anchor, portal_cd, revive, reviving, time_stop);

/** Something that sits on a unit for a while. All statuses of a match live in one list in creation order. */
struct Status {
  double id;
  StatusKind kind;
  double targetId;
  base::Ref<Exec> exec;
  double node;
  /** Identity for refreshing: a new application with the same key on the same unit replaces the old one. */
  std::string key;
  /** buff, debuff: the stat. */
  std::string stat;
  /** Magnitude: slow or haste fraction, stat amount, shield left, stack count, attacks left. */
  double value;
  /** Tick at which it ends. */
  double until;
  /** dot, hot: next pulse and ticks between pulses. */
  double next;
  double interval;
  /** dot: distance and stacks of the hit that applied it, so that scaling parts stay as they were delivered. */
  double dist;
  double stacks;
  double mul;
  /** Optional anchor coordinates for tether / location-bound statuses. */
  base::Opt<double> ax = base::none;
  base::Opt<double> ay = base::none;
  /** Optional linked entity id (taunt/fear/charm source, tether anchor). */
  base::Opt<double> anchorId = base::none;
};
CL_FIELDS(Status, id, kind, targetId, exec, node, key, stat, value, until, next, interval, dist, stacks, mul, ax, ay, anchorId);

CL_ENUM(ProgObjectTag, shot, homing, zone, sensor, ward, summon);

struct ShotObject {
  ProgObjectTag type = ProgObjectTag::shot;
  base::Ref<Exec> exec;
  double node;
  base::Ref<FxCtx> c;
  /** Metres per tick. */
  double vx;
  double vy;
  double speed;
  /** Metres left until it expires (or turns around). */
  double left;
  double travelled;
  /** Ids already hit on this leg. */
  base::Array<double> hits;
  double hitsLeft;
  double falloff;
  bool returning;
  /** hit.return: turns around at the end of its range; hits and multiplier of the way back. */
  bool returns;
  double backHits;
  double backMul;
  /** hit.bounce: remaining ricochets between targets and max search radius. */
  base::Opt<double> bouncesLeft = base::none;
  base::Opt<double> bounceRange = base::none;
  /** hit.stick: delay in seconds before firing del.line's onEnd at the stuck target's live position. */
  base::Opt<double> stickDelay = base::none;
  base::Opt<double> stickNode = base::none;
  /** mob.grapple: pulls the caster to the hit unit or wall. */
  base::Opt<bool> grapple = base::none;
  base::Opt<bool> grappleTerrain = base::none;
  base::Opt<double> grapplePullSpeed = base::none;
};
CL_FIELDS(ShotObject, type, exec, node, c, vx, vy, speed, left, travelled, hits, hitsLeft, falloff, returning, returns, backHits, backMul,
          bouncesLeft, bounceRange, stickDelay, stickNode, grapple, grappleTerrain, grapplePullSpeed);
CL_TAG(ShotObject, type);

struct HomingObject {
  ProgObjectTag type = ProgObjectTag::homing;
  base::Ref<Exec> exec;
  double node;
  base::Ref<FxCtx> c;
  /** Hard expiry tick so homing projectiles cannot live forever. */
  double until;
};
CL_FIELDS(HomingObject, type, exec, node, c, until);
CL_TAG(HomingObject, type);

CL_ENUM(ZoneObjectMode, zone, telegraph, trap, barrier, portal, wall, pickup, smoke, brush, time_stop);

CL_ENUM(ZoneObjectPickupWho, self, ally, any);

struct ZoneObject {
  ProgObjectTag type = ProgObjectTag::zone;
  ZoneObjectMode mode;
  base::Ref<Exec> exec;
  double node;
  base::Ref<FxCtx> c;
  double until;
  double next;
  double interval;
  /** Entity the zone follows (an aura), or 0. */
  double followId;
  /** Traps: enemies see it only from this close; 0 = visible like any zone. */
  double revealRange;
  /** Barriers: remaining projectile damage absorbed before shattering (0 = indestructible for lifetime). */
  base::Opt<double> hp = base::none;
  /** Portals: linked destination coordinates and whether enemy Operatives may also step through. */
  base::Opt<double> destX = base::none;
  base::Opt<double> destY = base::none;
  base::Opt<bool> bothTeams = base::none;
  /** Pickups: who may collect ("self" | "ally" | "any"). */
  base::Opt<ZoneObjectPickupWho> pickupWho = base::none;
  /** Entity ids whose spell shield blocked this dome activation (cc.time_stop). */
  base::Opt<base::Array<double>> blocked = base::none;
  /** Walls and barriers: whose movement and whose projectiles the object stops (programs/blocking.ts). */
  base::Opt<Stops> stopsMove = base::none;
  base::Opt<Stops> stopsShots = base::none;
};
CL_FIELDS(ZoneObject, type, mode, exec, node, c, until, next, interval, followId, revealRange, hp, destX, destY, bothTeams, pickupWho, blocked,
          stopsMove, stopsShots);
CL_TAG(ZoneObject, type);

/** A Sensor of wld.sensor: a small flying vision source that circles its owner. */
struct SensorObject {
  ProgObjectTag type = ProgObjectTag::sensor;
  base::Ref<Exec> exec;
  double node;
  double phase;
  double distance;
  double turn;
  double speed;
};
CL_FIELDS(SensorObject, type, exec, node, phase, distance, turn, speed);
CL_TAG(SensorObject, type);

/** A stationary remote vision eye (vis.remote_view). */
struct WardObject {
  ProgObjectTag type = ProgObjectTag::ward;
  base::Ref<Exec> exec;
  double node;
  double until;
};
CL_FIELDS(WardObject, type, exec, node, until);
CL_TAG(WardObject, type);

struct IllusionSnapshotBuffs {
  std::string name;
  double until;
};
CL_FIELDS(IllusionSnapshotBuffs, name, until);

/** A Program-spawned unit: decoy (Wave 5), turret, pet or clone (Wave 7). */
struct IllusionSnapshot {
  double seat;
  double maxHp;
  double hpFrac;
  double radius;
  base::Array<base::Ref<IllusionSnapshotBuffs>> buffs;
};
CL_FIELDS(IllusionSnapshot, seat, maxHp, hpFrac, radius, buffs);

CL_ENUM(SummonObjectRole, decoy, turret, pet, clone);

struct SummonObject {
  ProgObjectTag type = ProgObjectTag::summon;
  SummonObjectRole role;
  base::Ref<Exec> exec;
  double node;
  base::Ref<FxCtx> c;
  double until;
  /** Extra damage multiplier taken by illusions (clones). */
  base::Opt<double> damageTakenMul = base::none;
  /** Spawn-time visual snapshot for wld.decoy/wld.clone so enemies never live-read unseen owner state from fog. */
  base::Opt<base::Ref<IllusionSnapshot>> illusion = base::none;
};
CL_FIELDS(SummonObject, type, role, exec, node, c, until, damageTakenMul, illusion);
CL_TAG(SummonObject, type);

using ProgObject = base::Union<ShotObject, HomingObject, ZoneObject, SensorObject, WardObject, SummonObject>;

/** Run-time state of one equipped Program of one player. */
struct ProgramState {
  base::Ref<CompiledProgram> prog;
  double charges;
  /** Progress toward the next charge, 0 to 1. All recharge sources feed this one number. */
  double fill;
  /** Recast: index of the next stage (0 = the first cast) and the tick until which the next stage may be cast. */
  double stage;
  double recastUntil;
  /** Toggle or always-on passive: the execution whose statuses and zones are live, or null. */
  base::Null<base::Ref<Exec>> live;
  /** Proc counter of an on-hit Daemon, and its "every n-th" counter. */
  double procAcc;
  double nth;
  /** Next tick of a periodic trigger. */
  double nextPeriodic;
  /** Granted by a rule (a camp buff) instead of bought. */
  base::Opt<bool> granted = base::none;
};
CL_FIELDS(ProgramState, prog, charges, fill, stage, recastUntil, live, procAcc, nth, nextPeriodic, granted);

struct CastState {
  base::Ref<ProgramState> ps;
  double endTick;
  double stage;
  base::Ref<FxCtx> c;
  base::Opt<double> copyUntil = base::none;
  base::Opt<base::Ref<CompiledProgram>> copySource = base::none;
};
CL_FIELDS(CastState, ps, endTick, stage, c, copyUntil, copySource);

struct ChannelState {
  base::Ref<ProgramState> ps;
  base::Ref<Exec> exec;
  double startTick;
  double endTick;
  double nextTick;
  base::Ref<FxCtx> c;
};
CL_FIELDS(ChannelState, ps, exec, startTick, endTick, nextTick, c);

/** Standing stats of a build: the regulation Operative plus Augments plus always-on passives. */
struct Standing {
  double weaponPower;
  double fireRate;
  double integrity;
  double plating;
  double firewall;
  double moveSpeed;
  double compute;
  double bandwidth;
  double bandwidthRegen;
  double energy;
  double energyRegen;
  double regen;
  double attackRange;
  double projectileSpeed;
  double visionRange;
  double radius;
  double resilience;
  double critChance;
  double lifesteal;
  double kineticPen;
  double techPen;
  double healPower;
  double rechargeHaste;
};
CL_FIELDS(Standing, weaponPower, fireRate, integrity, plating, firewall, moveSpeed, compute, bandwidth, bandwidthRegen, energy, energyRegen, regen,
          attackRange, projectileSpeed, visionRange, radius, resilience, critChance, lifesteal, kineticPen, techPen, healPower, rechargeHaste);

/** What a delivery hands down to the things it delivers. */
struct PriceEnv {
  double w;
  double wFull;
  double rel;
  double gate;
  bool self;
  double every;
  double cast;
  double n;
  double units;
  double pve;
  double siege;
  double fire;
  double condScale;
  base::Array<std::string> condKeys;
  double maxRange;
};
CL_FIELDS(PriceEnv, w, wFull, rel, gate, self, every, cast, n, units, pve, siege, fire, condScale, condKeys, maxRange);

CL_ENUM(PricerStatValuePart, fight, siege);

CL_ENUM(PricerTimedStatValuePart, fight, siege);

CL_ENUM(PricerAddUptimeBucket, immune, stealth, revive, summon);

/** What block modules may ask of the price function while they are being priced. */
class Pricer {
 public:
  virtual ~Pricer() = default;
  base::Ref<Rules> rules;
  virtual double k(std::string name) = 0;
  base::Ref<Standing> stats;
  base::Ref<Standing> baseStats;
  double reaction;
  double foes;
  double g;
  double g1;
  double uses;
  bool isPeriodic;
  virtual double slot(base::Ref<CNode> n, std::string slot, base::Ref<PriceEnv> env) = 0;
  virtual double amount(base::Ref<Amount> a, base::Ref<CNode> n) = 0;
  virtual double statValue(std::string stat, double delta, base::Opt<PricerStatValuePart> part = base::none) = 0;
  virtual double timedStatValue(std::string stat, double amount, double uptime, base::Opt<PricerTimedStatValuePart> part = base::none) = 0;
  virtual void timedBuff(std::string stat, double amount, double uptime) = 0;
  virtual void standing(std::string stat, double amount) = 0;
  virtual void hits(double count) = 0;
  virtual void note(base::Ref<CNode> n, std::string term, double value) = 0;
  bool sustained;
  bool holding;
  virtual base::Ref<CNode> node(double idx) = 0;
  double stacks;
  double mul;
  bool chargedTrigger;
  virtual void boost(base::Ref<CNode> n, std::string scope, double secs, double fill, double applications,
                     base::Opt<bool> needsTarget = base::none) = 0;
  virtual void rechargeBoost(base::Ref<CNode> n, double pct, double seconds, bool sustained, double weight) = 0;
  virtual void lifesteal(base::Ref<CNode> n, double pct, base::Array<std::string> sources, double uptime) = 0;
  virtual void addControl(base::Ref<CNode> n, base::Ref<PriceEnv> env, double holdSeconds, double lockWeight) = 0;
  virtual void addUptime(PricerAddUptimeBucket bucket, double amount, base::Ref<PriceEnv> env) = 0;
  virtual void echo(base::Ref<CNode> n, double pct, double window, double arrives, base::Ref<PriceEnv> env) = 0;
};

base::Ref<FxCtx> childCtx(base::Ref<FxCtx> c);

base::Ref<FxCtx> blankCtx(double x, double y);

/** A duration that never ends within a match (standing statuses and zones). */
inline constexpr double FOREVER = 2000000000;

}  // namespace cl::sim
