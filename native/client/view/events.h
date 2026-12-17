// The beats of a match, out of the client's logic: everything that happens at a moment (as opposed to the state a
// Frame holds). Effects, sound, the announcer, combat numbers and the camera hang on these. One stream, in time
// order, handed out once per frame with the Frame (Frame::events): the beats that became due on the display clock
// since the previous frame, plus the client's own predictions the moment the player acts.
//
// The server's events (packages/sim/src/systems/events.ts, ViewEvent) arrive here one for one, placed on the
// display clock; the client adds what it derives (a predicted attack, a prediction taken back, a relocation).
// Beats that depend on a clip's marker (the frame a fist lands) are not here: the Figures module raises those.
#pragma once

#include <variant>

#include "client/view/entities.h"
#include "client/view/types.h"

namespace cl::view {

enum class DamageType : std::uint8_t { Kinetic, Tech, Override };
/** The rules' SourceKind (packages/sim/src/types.ts), in its order. */
enum class SourceKind : std::uint8_t { BasicAttack, Program, Daemon, Dot, Summon, Reflect, World, Structure, Drone, Neutral };

/** A basic attack begins its wind-up. The matching AttackRelease follows unless the attack is cancelled. */
struct AttackWindup {
  EntityId attacker = kNoEntity;
  EntityId target = kNoEntity;
  Vec2 targetPos;
  Seconds releaseAt = 0;
  int combo = 0;           // Action::combo of the attack
  bool melee = false;      // the target stood within melee reach at the start (Action::reach <= 1.2 m)
  bool predicted = false;  // the own Operative's, shown before the server confirms
};

/** The attack leaves the attacker: a melee hit lands now, a projectile starts its flight (its entity follows). */
struct AttackRelease {
  EntityId attacker = kNoEntity;
  EntityId target = kNoEntity;  // kNoEntity when the viewer does not see the target
  List<EntityId> extraTargets;  // split volley
  Vec2 from;
  Vec2 to;
  /** When the hit lands: now for melee, the projectile's arrival otherwise. */
  Seconds impactAt = 0;
  bool melee = false;
  int combo = 0;
  /** The projectile's entity, if the attack flies (kNoEntity for melee and instant hits). */
  EntityId shot = kNoEntity;
  bool predicted = false;
};

/** A chaining arc hit these units in order. */
struct AttackArc {
  EntityId attacker = kNoEntity;
  List<EntityId> targets;
  Text program;
};

/**
 * A prediction the server did not confirm is taken back: what was started for it ends without an impact. Every
 * predicted thing of that action ends with it: its shots and zones leave the lists in the same frame.
 */
struct PredictionRetracted {
  EntityId entity = kNoEntity;
  std::uint32_t actionSerial = 0;
};

struct Damage {
  EntityId target = kNoEntity;
  EntityId attacker = kNoEntity;  // kNoEntity if the attacker was not visible
  Vec2 pos;                       // where the target stood
  float amount = 0.f;
  float absorbed = 0.f;  // part a shield took
  int combo = 0;         // basic attacks: Action::combo of the attack that hit
  bool melee = false;    // basic attacks: it was a melee hit
  DamageType damageType = DamageType::Kinetic;
  SourceKind sourceKind = SourceKind::BasicAttack;
  Text program;  // empty for basic attacks and unseen attackers
  bool critical = false;
  /** A Program's hit of a cast that counts as an ultimate (the fourth slot, or a Program the game treats as one). */
  bool ultimate = false;
  /** The shape of the Program that hit; None for basic attacks. */
  AimShape shape = AimShape::None;
  /** Critical, or at least 15 % of the target's maximum integrity (hitFeedbackModel.ts): a larger reaction. */
  bool heavy = false;
  /** How much the hit concerns the viewer (hitFeedbackModel.ts, hitPriority): decides how loud the reaction is. */
  enum class Priority : std::uint8_t { Ambient, Observed, Personal, Danger } priority = Priority::Ambient;
  /** The hit took the target's last integrity (the Death beat follows). */
  bool lethal = false;
};

struct Heal {
  EntityId target = kNoEntity;
  EntityId source = kNoEntity;
  Vec2 pos;
  float amount = 0.f;
};

enum class CastAim : std::uint8_t { None, Point, Ally, Enemy };

/** A cast takes effect as a command: the wind-up starts (or, with windup 0, the effect happens now). */
struct CastStart {
  EntityId caster = kNoEntity;
  Text program;
  AimShape shape = AimShape::None;
  CastAim aim = CastAim::None;
  EntityId target = kNoEntity;
  Vec2 from;
  Vec2 to;
  Seconds releaseAt = 0;
  /** Recast: the stage being cast, from 1. */
  int stage = 1;
  /** The fourth slot, or a Program the game treats as an ultimate: the larger effect and, for the own, the cut-in. */
  bool ultimate = false;
  /** Shape `Move`: metres the body will travel. */
  float dashLength = 0.f;
  bool predicted = false;
};

/** The own Operative's cast or channel ended otherwise than by completing (interrupted, cancelled, out of range). */
struct CastEnded {
  Text program;
  Text reason;
};

struct Death {
  EntityId entity = kNoEntity;
  EntityKind kind = EntityKind::Drone;
  Text subtype;
  Relation relation = Relation::Neutral;
  Vec2 pos;
  Vec2 facing{0.f, 1.f};
};

struct Respawn {
  EntityId entity = kNoEntity;
  Vec2 pos;
};

/** Scoreboard news: an Operative was eliminated. */
struct Kill {
  Seat victim = kNoSeat;
  Seat killer = kNoSeat;
  List<Seat> assists;
};

enum class StructureChange : std::uint8_t { Destroyed, Down, Restored };

struct StructureChanged {
  EntityId structure = kNoEntity;
  Text kind;
  Relation relation = Relation::Neutral;
  Vec2 pos;
  StructureChange change = StructureChange::Down;
};

struct WaveLeft {
  int wave = 0;
};

/** A unit the viewer sees collected a camp buff. */
struct PickupTaken {
  EntityId entity = kNoEntity;
  Text buff;
  Vec2 pos;
  Seconds lasts = 0;
};

enum class ObjectiveChange : std::uint8_t { Captured, Spawned, Taken };

struct ObjectiveChanged {
  ObjectiveType objective = ObjectiveType::Relay;
  ObjectiveChange change = ObjectiveChange::Captured;
  bool hasTeam = false;
  Relation relation = Relation::Neutral;
  Vec2 pos;
  Text lane;
};

/** Private to the viewer: Credits arrived. */
struct Credits {
  float amount = 0.f;
  Text reason;
};

/** Private to the viewer: the killing blow on a Drone or neutral. */
struct LastHit {
  EntityId target = kNoEntity;
  Vec2 pos;
  bool neutral = false;
  Text subtype;
  bool denied = false;
  float credits = 0.f;
};

/** Private to the viewer: a commit went through. The shop's model already shows the result. */
struct Purchase {
  float cost = 0.f;
  float refund = 0.f;
};

/** Private to the viewer: the server refused a command. `reason` is the rules' code; the HUD words it. */
struct Rejected {
  Text command;
  Text reason;
};

enum class UplinkStep : std::uint8_t { Start, Break, Depart, Arrive };

/** An Operative's recall to its base changes state (uplinkState.ts, UplinkTransition). */
struct Uplink {
  EntityId entity = kNoEntity;
  UplinkStep step = UplinkStep::Start;
  Vec2 pos;
};

/** The own Operative was moved discontinuously (Uplink, respawn, teleport, swap, portal, rewind): the camera glides. */
struct Relocation {
  Vec2 from;
  Vec2 to;
};

struct MatchEnded {
  bool draw = false;
  Relation winner = Relation::Neutral;  // Ally: the viewer's team won
};

/** The match clock passed a point the announcer or the HUD marks (first wave soon, Relay live, ...). */
struct ClockMark {
  Text id;
};

using Beat = std::variant<AttackWindup, AttackRelease, AttackArc, PredictionRetracted, Damage, Heal, CastStart, CastEnded, Death, Respawn, Kill,
                          StructureChanged, WaveLeft, PickupTaken, ObjectiveChanged, Credits, LastHit, Purchase, Rejected, Uplink, Relocation,
                          MatchEnded, ClockMark>;

struct Event {
  /** Display-clock time the beat belongs to (at or before the frame's `now`). */
  Seconds at = 0;
  /** The rules' tick it came from; -1 for beats the client derived. */
  Tick tick = -1;
  Beat beat;
};

}  // namespace cl::view
