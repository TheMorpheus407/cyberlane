// Events of a command window. Each event is recorded once as the truth (server side) and, filtered at the moment
// it happens, once per team that may perceive it. Entity references in team events are that team's aliases.
#pragma once

#include <string>

#include "base/base.h"
#include "sim/content/data.h"

namespace cl::sim {

struct DamageInstance;
struct Entity;
CL_ENUM_DECLARED(SourceKind);
struct World;
CL_ENUM_DECLARED(StructureChange);
CL_ENUM_DECLARED(ObjectiveChange);

CL_ENUM(SimEventTag, damage, kill, lastHit, structure, wave, camp, pickup, buff, objective, purchase, cast, matchEnd);

struct SimEventDamage {
  SimEventTag type = SimEventTag::damage;
  double tick;
  double targetId;
  double amount;
  base::Ref<DamageInstance> instance;
};
CL_FIELDS(SimEventDamage, type, tick, targetId, amount, instance);
CL_TAG(SimEventDamage, type);

struct SimEventKill {
  SimEventTag type = SimEventTag::kill;
  double tick;
  double victimSeat;
  double killerSeat;
  base::Array<double> assistSeats;
  SourceKind source;
};
CL_FIELDS(SimEventKill, type, tick, victimSeat, killerSeat, assistSeats, source);
CL_TAG(SimEventKill, type);

struct SimEventLastHit {
  SimEventTag type = SimEventTag::lastHit;
  double tick;
  double seat;
  double entityId;
  std::string subtype;
  bool denied;
  double credits;
};
CL_FIELDS(SimEventLastHit, type, tick, seat, entityId, subtype, denied, credits);
CL_TAG(SimEventLastHit, type);

struct SimEventStructure {
  SimEventTag type = SimEventTag::structure;
  double tick;
  double structureId;
  std::string mapId;
  StructureChange change;
  double byTeam;
};
CL_FIELDS(SimEventStructure, type, tick, structureId, mapId, change, byTeam);
CL_TAG(SimEventStructure, type);

struct SimEventWave {
  SimEventTag type = SimEventTag::wave;
  double tick;
  double lane;
  double wave;
};
CL_FIELDS(SimEventWave, type, tick, lane, wave);
CL_TAG(SimEventWave, type);

struct SimEventCamp {
  SimEventTag type = SimEventTag::camp;
  double tick;
  double camp;
  double seat;
};
CL_FIELDS(SimEventCamp, type, tick, camp, seat);
CL_TAG(SimEventCamp, type);

// M5. pickup: `originTeam` is the team that cleared the camp or whose member dropped the buff (-1 unknown);
// `fresh` marks a camp's drop (the other kind is the buff of a dead holder).
struct SimEventPickup {
  SimEventTag type = SimEventTag::pickup;
  double tick;
  double seat;
  std::string buff;
  double originTeam;
  bool fresh;
};
CL_FIELDS(SimEventPickup, type, tick, seat, buff, originTeam, fresh);
CL_TAG(SimEventPickup, type);

CL_ENUM(SimEventBuffChange, expired, dropped);
struct SimEventBuff {
  SimEventTag type = SimEventTag::buff;
  double tick;
  double seat;
  std::string buff;
  SimEventBuffChange change;
};
CL_FIELDS(SimEventBuff, type, tick, seat, buff, change);
CL_TAG(SimEventBuff, type);

CL_ENUM(SimEventObjectiveObjective, relay, wrecker);
struct SimEventObjective {
  SimEventTag type = SimEventTag::objective;
  double tick;
  SimEventObjectiveObjective objective;
  ObjectiveChange change;
  double team;
  double from;
  double lane;
  base::Opt<double> seat = base::none;
  base::Opt<double> entityId = base::none;
};
CL_FIELDS(SimEventObjective, type, tick, objective, change, team, from, lane, seat, entityId);
CL_TAG(SimEventObjective, type);

struct SimEventPurchase {
  SimEventTag type = SimEventTag::purchase;
  double tick;
  double seat;
  double cost;
  double refund;
};
CL_FIELDS(SimEventPurchase, type, tick, seat, cost, refund);
CL_TAG(SimEventPurchase, type);

struct SimEventCast {
  SimEventTag type = SimEventTag::cast;
  double tick;
  double seat;
  std::string program;
};
CL_FIELDS(SimEventCast, type, tick, seat, program);
CL_TAG(SimEventCast, type);

struct SimEventMatchEnd {
  SimEventTag type = SimEventTag::matchEnd;
  double tick;
  double winner;
};
CL_FIELDS(SimEventMatchEnd, type, tick, winner);
CL_TAG(SimEventMatchEnd, type);

/** Authoritative record. Entity fields are real ids. Never handed to a client. */
using SimEvent = base::Union<SimEventDamage, SimEventKill, SimEventLastHit, SimEventStructure, SimEventWave, SimEventCamp, SimEventPickup,
                             SimEventBuff, SimEventObjective, SimEventPurchase, SimEventCast, SimEventMatchEnd>;

CL_ENUM(StructureChange, destroyed, down, restored);

/** Relay: captured. Wrecker: spawned (it stands in its pit), taken (destroyed by a team), joined (its mech set off). */
CL_ENUM(ObjectiveChange, captured, spawned, taken, joined);

CL_ENUM(ViewEventTag, damage, attack, attackArc, death, respawn, kill, structure, wave, pickup, objective, credits, lastHit, purchase, rejected,
        matchEnd, cast, castEnded, heal, quote);

struct ViewEventDamage {
  ViewEventTag type = ViewEventTag::damage;
  double tick;
  double target;
  /** Null if the attacker was not visible to your team. */
  base::Null<double> attacker;
  double amount;
  DamageType damageType;
  SourceKind sourceKind;
  /**
   * M3: id of the Program that dealt the damage. Given only with the attacker (ids are unique per build and
   * builds are public, so the id alone would name an unseen owner); null for basic attacks.
   */
  base::Opt<base::Null<std::string>> program = base::none;
  /** M3: part of the damage that a shield took. */
  base::Opt<double> absorbed = base::none;
  /** A critical basic attack, when its attacker is visible. */
  base::Opt<bool> critical = base::none;
};
CL_FIELDS(ViewEventDamage, type, tick, target, attacker, amount, damageType, sourceKind, program, absorbed, critical);
CL_TAG(ViewEventDamage, type);

struct ViewEventAttack {
  ViewEventTag type = ViewEventTag::attack;
  double tick;
  double attacker;
  base::Null<double> target;
  /** Handles of secondary split-volley targets (del.split) around the primary target that your team sees. */
  base::Opt<base::Array<double>> extraTargets = base::none;
};
CL_FIELDS(ViewEventAttack, type, tick, attacker, target, extraTargets);
CL_TAG(ViewEventAttack, type);

struct ViewEventAttackArc {
  ViewEventTag type = ViewEventTag::attackArc;
  double tick;
  /** Null if the attacker was not visible to your team. */
  base::Null<double> attacker;
  /** Ordered handles of the visible units hit by a chaining arc (del.chain). */
  base::Array<double> targets;
  /** Id of the Program behind the chain; given only together with a visible attacker. */
  base::Null<std::string> program;
};
CL_FIELDS(ViewEventAttackArc, type, tick, attacker, targets, program);
CL_TAG(ViewEventAttackArc, type);

struct ViewEventDeath {
  ViewEventTag type = ViewEventTag::death;
  double tick;
  double entity;
};
CL_FIELDS(ViewEventDeath, type, tick, entity);
CL_TAG(ViewEventDeath, type);

struct ViewEventRespawn {
  ViewEventTag type = ViewEventTag::respawn;
  double tick;
  double entity;
};
CL_FIELDS(ViewEventRespawn, type, tick, entity);
CL_TAG(ViewEventRespawn, type);

struct ViewEventKill {
  ViewEventTag type = ViewEventTag::kill;
  double tick;
  double victimSeat;
  double killerSeat;
  base::Array<double> assistSeats;
};
CL_FIELDS(ViewEventKill, type, tick, victimSeat, killerSeat, assistSeats);
CL_TAG(ViewEventKill, type);

struct ViewEventStructure {
  ViewEventTag type = ViewEventTag::structure;
  double tick;
  double structure;
  StructureChange change;
};
CL_FIELDS(ViewEventStructure, type, tick, structure, change);
CL_TAG(ViewEventStructure, type);

struct ViewEventWave {
  ViewEventTag type = ViewEventTag::wave;
  double tick;
  double wave;
};
CL_FIELDS(ViewEventWave, type, tick, wave);
CL_TAG(ViewEventWave, type);

/** A unit you see collected a buff. M5: `ticks` is how long the buff will last on it. */
struct ViewEventPickup {
  ViewEventTag type = ViewEventTag::pickup;
  double tick;
  double entity;
  std::string buff;
  bool implemented;
  base::Opt<double> ticks = base::none;
};
CL_FIELDS(ViewEventPickup, type, tick, entity, buff, implemented, ticks);
CL_TAG(ViewEventPickup, type);

CL_ENUM(ViewEventObjectiveObjective, relay, wrecker);
CL_ENUM(ViewEventObjectiveChange, captured, spawned, taken);
/**
 * M5, public: the Relay changed hands (`captured`, with the new holder), the Wrecker stands in its pit
 * (`spawned`, team null) or was taken (`taken`, with the team and the lane its mech will join).
 */
struct ViewEventObjective {
  ViewEventTag type = ViewEventTag::objective;
  double tick;
  ViewEventObjectiveObjective objective;
  ViewEventObjectiveChange change;
  base::Null<TeamName> team;
  base::Null<std::string> lane;
};
CL_FIELDS(ViewEventObjective, type, tick, objective, change, team, lane);
CL_TAG(ViewEventObjective, type);

struct ViewEventCredits {
  ViewEventTag type = ViewEventTag::credits;
  double tick;
  double amount;
  std::string reason;
};
CL_FIELDS(ViewEventCredits, type, tick, amount, reason);
CL_TAG(ViewEventCredits, type);

CL_ENUM(ViewEventLastHitKind, drone, neutral);
/**
 * Private, to the player who dealt the killing blow on a Drone or neutral (M2/M3 merge). `target` is the unit's
 * handle if your team saw it die; `denied` marks a deny of an own Drone (which pays you nothing); `credits` is
 * what the blow paid you.
 */
struct ViewEventLastHit {
  ViewEventTag type = ViewEventTag::lastHit;
  double tick;
  base::Null<double> target;
  ViewEventLastHitKind kind;
  std::string subtype;
  bool denied;
  double credits;
};
CL_FIELDS(ViewEventLastHit, type, tick, target, kind, subtype, denied, credits);
CL_TAG(ViewEventLastHit, type);

struct ViewEventPurchase {
  ViewEventTag type = ViewEventTag::purchase;
  double tick;
  double cost;
  base::Opt<double> refund = base::none;
  double credits;
  base::Opt<double> price = base::none;
  base::Opt<double> revision = base::none;
};
CL_FIELDS(ViewEventPurchase, type, tick, cost, refund, credits, price, revision);
CL_TAG(ViewEventPurchase, type);

struct ViewEventRejected {
  ViewEventTag type = ViewEventTag::rejected;
  double tick;
  double seq;
  std::string command;
  std::string reason;
  base::Opt<base::Array<std::string>> errors = base::none;
};
CL_FIELDS(ViewEventRejected, type, tick, seq, command, reason, errors);
CL_TAG(ViewEventRejected, type);

CL_ENUM(ViewEventMatchEndWinner, A, B, draw);
struct ViewEventMatchEnd {
  ViewEventTag type = ViewEventTag::matchEnd;
  double tick;
  ViewEventMatchEndWinner winner;
};
CL_FIELDS(ViewEventMatchEnd, type, tick, winner);
CL_TAG(ViewEventMatchEnd, type);

CL_ENUM(ViewEventCastAim, none, point, ally, enemy);
// ---- M3: Programs. A cast is perceived by whoever sees the caster when the command takes effect.
struct ViewEventCast {
  ViewEventTag type = ViewEventTag::cast;
  double tick;
  double caster;
  /** Program id from the caster's public build. */
  std::string program;
  /** Ticks of wind-up before the effect; 0 = at once. */
  double windup;
  /** What the cast names: nothing, a point, or a unit (ally or enemy). */
  ViewEventCastAim aim;
  /** The unit named, if your team sees it. */
  base::Null<double> target;
  /** Aim point of the cast (for targeted casts: where the target stood). */
  double x;
  double y;
};
CL_FIELDS(ViewEventCast, type, tick, caster, program, windup, aim, target, x, y);
CL_TAG(ViewEventCast, type);

struct ViewEventCastEnded {
  ViewEventTag type = ViewEventTag::castEnded;
  double tick;
  std::string program;
  std::string reason;
};
CL_FIELDS(ViewEventCastEnded, type, tick, program, reason);
CL_TAG(ViewEventCastEnded, type);

struct ViewEventHeal {
  ViewEventTag type = ViewEventTag::heal;
  double tick;
  double target;
  double amount;
  base::Opt<double> source = base::none;
};
CL_FIELDS(ViewEventHeal, type, tick, target, amount, source);
CL_TAG(ViewEventHeal, type);

// Answer to a quote command, to the asking seat only.
struct ViewEventQuote {
  ViewEventTag type = ViewEventTag::quote;
  double tick;
  double seq;
  bool ok;
  double cost;
  double refund;
  double price;
  double revision;
  base::Null<std::string> reason;
  base::Array<std::string> errors;
};
CL_FIELDS(ViewEventQuote, type, tick, seq, ok, cost, refund, price, revision, reason, errors);
CL_TAG(ViewEventQuote, type);

/** What a team or a single player may perceive. Entity fields are aliases; null means "not known to you". */
using ViewEvent =
    base::Union<ViewEventDamage, ViewEventAttack, ViewEventAttackArc, ViewEventDeath, ViewEventRespawn, ViewEventKill, ViewEventStructure,
                ViewEventWave, ViewEventPickup, ViewEventObjective, ViewEventCredits, ViewEventLastHit, ViewEventPurchase, ViewEventRejected,
                ViewEventMatchEnd, ViewEventCast, ViewEventCastEnded, ViewEventHeal, ViewEventQuote>;

void clearWindowEvents(base::Ref<World> world);

/** Public events go to both teams unchanged. */
void emitPublic(base::Ref<World> world, ViewEvent ev);

void emitPrivate(base::Ref<World> world, double seat, ViewEvent ev);

/** A team perceives damage if it sees the target; it learns the attacker only if it sees the attacker too. */
void emitDamage(base::Ref<World> world, base::Ref<Entity> target, base::Opt<base::Ref<Entity>> attacker, base::Ref<DamageInstance> inst, double dealt,
                double absorbed = 0);

/** A team perceives an attack being launched only if it sees the attacker. Secondary split targets are fog-filtered. */
void emitAttack(base::Ref<World> world, base::Ref<Entity> attacker, base::Ref<Entity> target,
                base::Opt<base::Array<base::Ref<Entity>>> extraTargets = base::none);

/**
 * Emits the ordered jump chain of a `del.chain` release. Each team receives only the targets it sees, in jump order;
 * if no target is visible, the team receives nothing. The attacker and Program id are named only if the team sees
 * the attacker (matching `emitDamage`, decision 54).
 */
void emitAttackArc(base::Ref<World> world, base::Opt<base::Ref<Entity>> attacker, base::Array<base::Ref<Entity>> targets,
                   base::Null<std::string> programId);

CL_ENUM(EmitCastAim, none, point, ally, enemy);
/**
 * A cast is perceived by the teams that see the caster at that moment, with its aim: the wind-up is the warning
 * a dodging script works with. A cast from the fog is not perceived; what it creates is seen when it enters vision.
 */
void emitCast(base::Ref<World> world, base::Ref<Entity> caster, std::string program, double windup, base::Opt<base::Ref<Entity>> target, double x,
              double y, EmitCastAim aim);

/** Healing is perceived by the teams that see the unit healed. */
void emitHeal(base::Ref<World> world, base::Ref<Entity> target, double amount, base::Opt<base::Ref<Entity>> source = base::none);

CL_ENUM(EmitSeenType, death, respawn);
void emitSeen(base::Ref<World> world, EmitSeenType type, base::Ref<Entity> e);

void emitStructureChange(base::Ref<World> world, base::Ref<Entity> s, StructureChange change);

}  // namespace cl::sim
