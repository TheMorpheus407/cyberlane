// What stands, walks and flies on the map in one frame, as it is to be drawn: positions already interpolated or
// predicted, times already on the display clock, colours already decided by relation. The fields that are the rules
// core's (packages/sim/src/view/types.ts: EntityView, StructureView, ZoneView, ObjectiveView) keep their names.
#pragma once

#include "client/view/types.h"

namespace cl::view {

enum class EntityKind : std::uint8_t { Operative, Drone, Neutral, Projectile, Pickup, Sensor };

/**
 * What a body is doing, as far as it decides the picture: the drawing side maps it to clips, the effect side hangs
 * its beats on the same times. One action at a time; a new `serial` means it started anew (the same kind again too).
 */
enum class ActionKind : std::uint8_t {
  Idle,
  Move,
  Attack,     // basic attack: wind-up from `startedAt`, release at `releaseAt`, recovery until `endsAt`
  Cast,       // wind-up of a Program until `releaseAt`
  Channel,    // channel of a Program until `endsAt`
  Dash,       // moved by a Program along `aim` (dash, leap, blink landing): `startedAt` to `endsAt`
  Displaced,  // moved by somebody else (push, pull, knock-up): cannot act
  Stunned,
  Uplink,   // recall to the base: the channel until `endsAt`, see `progress` and `anticipation`
  Dead,     // from the death (`startedAt`) until the body is removed (`endsAt`; Operatives: until the respawn if earlier)
  Spawn,    // just (re)appeared: `startedAt` is the moment
  Victory,  // the match ended and this body's team won
};

/** The geometry a cast is aimed with (ProgramDef's delivery; decides the cast clip and the aim indicator). */
enum class AimShape : std::uint8_t { None, Self, Target, Line, Cone, Circle, Nova, Move };  // Nova: a circle around the caster

struct Action {
  ActionKind kind = ActionKind::Idle;
  std::uint32_t serial = 0;
  Seconds startedAt = 0;
  /** Attack: the hit lands or the projectile leaves. Cast: the wind-up ends. 0 when the action has no such moment. */
  Seconds releaseAt = 0;
  /** 0 = open-ended (idle, move, stunned until the status says otherwise). */
  Seconds endsAt = 0;
  /** Attack and targeted casts: the unit aimed at, if seen. */
  EntityId target = kNoEntity;
  /** Attack: where the target stood. Cast, dash: the aim point. */
  Vec2 aim;
  /** Attack: edge-to-edge distance to the target at the start, in metres (melee or ranged clip: Figures decides). */
  float reach = 0.f;
  /** Cast, channel, dash: Program id from the caster's public build; empty for a basic attack. */
  Text program;
  AimShape shape = AimShape::None;
  /** Attack: which of the figure's attack variants in a row this is, counted from 0 (resets after 1.85 s without one). */
  int combo = 0;
  /** Channel, Uplink: 0..1 through the channel. */
  float progress = 0.f;
  /** Uplink: 0..1 through the last moments before the departure (the window is min(0.45 s, 22 % of the channel)). */
  float anticipation = 0.f;
  /** True while this is the client's own prediction that the server has not confirmed yet. */
  bool predicted = false;
};

enum class StatusKind : std::uint8_t { Slow, Haste, Stun, Root, Airborne, Buff, Debuff, Shield, Dot, Hot, Stack, Reveal, Empower };

/** A status on a visible unit (EffectView). */
struct Status {
  StatusKind kind = StatusKind::Buff;
  /** The rules' own kind string ("spell_shield", "stasis", "taunt", ...): the kinds the enum does not name are told apart by it. */
  Text rules;
  Text name;  // buff, debuff: the stat; stack: the stack's name; otherwise empty
  float value = 0.f;
  Seconds endsAt = 0;  // 0 = no end (always-on passives, toggles)
  bool hostile = false;
};

/** A camp buff an Operative holds or a pickup carries (BuffView): ESCORT, BITE or OVERCLOCK. */
struct CampBuff {
  Text id;    // "ESCORT", "BITE", "OVERCLOCK" in every language: what the icon, the colour and the effects go by
  Text name;  // what is shown
  Seconds endsAt = 0;
  float left = 1.f;  // share of its time that is left, 0..1
};

enum class BarRank : std::uint8_t { Other, Operative, Focus, Own };

/**
 * The bar over a unit or structure. Decided by the client's logic (who shows one, what it holds); laid out and
 * drawn by the interface (sizes per kind, separation on the screen, colours by relation are its own).
 * A shield is not on the bar: it is the bubble around the body (Entity::shield).
 */
struct Bar {
  bool shown = false;
  /** As shown: integrity drops when the hit lands on the screen, not when the server said so. */
  float integrity = 0.f;
  float maxIntegrity = 0.f;
  /** Number of segments (Operatives: round(maxIntegrity / 100)); 0 = an undivided bar. */
  int segments = 0;
  /** Integrity lost in the last moments, shown as a white band. The client drains it (it holds 0.22 s, then loses 0.9 of the bar per second); the interface draws what is here. */
  float recentLoss = 0.f;
  /** The bar's size and its height above the ground in metres (the table per kind; structures by their model's height). */
  float width = 0.f;
  float thickness = 0.f;
  float above = 0.f;
  /** Enemy Drones, with the setting on: the fraction of the bar below which the own basic attack kills; 0 = no mark. */
  float lastHitMark = 0.f;
  /** Operatives: weapon charge 0..1 (own team: progress; enemies: 0 or 1). */
  float attackCharge = 0.f;
  /** Which bars win when they would cover each other. */
  BarRank rank = BarRank::Other;
  /** The unit stands in ground the viewer does not see right now (structures): the bar is dimmed. */
  bool dimmed = false;
  /** Operatives: the player's name; empty otherwise. */
  Text label;
};

/** The ring on the ground under a unit: team colour by relation, and what the player's pointer does with it. */
struct Ring {
  bool shown = false;
  float radius = 0.f;
  bool hovered = false;   // under the pointer
  bool targeted = false;  // the own Operative's attack or cast target
};

struct Entity {
  EntityId id = kNoEntity;
  EntityKind kind = EntityKind::Drone;
  /** Drones, neutrals, summons, projectiles, pickups: the rules' subtype. Operatives: the figure id ("halo"). */
  Text subtype;
  Team team = Team::Neutral;
  Relation relation = Relation::Neutral;
  Seat seat = kNoSeat;
  Text lane;  // Drones: lane id; otherwise empty

  // Where and how it is drawn this frame.
  Vec2 pos;
  Vec2 facing{0.f, 1.f};  // unit vector in map space
  /** Unit travel direction as drawn, zero while it stands; `speed` is the drawn speed in metres per second
      (smoothed over three frames, so that a clip's pace does not flicker). Not the rules' moveSpeed. */
  Vec2 travel;
  float speed = 0.f;
  float radius = 0.f;  // hit area in metres; Operatives grow with the Chassis Augment (0.5 to 1.25)
  /**
   * 1 while the viewer's team sees it. The client lists only what is seen, and things appear and are gone as in the
   * browser; a value below 1 is the client's choice to ease that and may stay unused. The dead are not faded by
   * this: a fallen body is listed with Action Dead until `action.endsAt`, and the drawing side lets it go over its
   * last 0.8 s.
   */
  float presence = 1.f;
  Action action;

  // State of the rules.
  float integrity = 0.f;
  float maxIntegrity = 0.f;
  float shield = 0.f;
  float moveSpeed = 0.f;
  bool disabled = false;
  bool rooted = false;
  bool inert = false;
  /** Own team's Operatives: concealed from the other team right now. */
  bool hidden = false;
  /** 0..1, how concealed the body is shown: follows `hidden` at 8 per second, and an own act shows the body at once. */
  float concealed = 0.f;
  /** A clone or decoy of the Operative `sourceId`: drawn as that figure, as a hologram. */
  bool decoy = false;
  /** The client's own prediction (a shot in flight, see Frame::entities). */
  bool predicted = false;
  List<Status> statuses;
  List<CampBuff> buffs;
  EntityId targetId = kNoEntity;
  EntityId sourceId = kNoEntity;
  /** Projectiles and Program-made things: the Program behind it, if its owner is seen; else empty. */
  Text program;
  float rangeLeft = 0.f;  // projectiles of a Program: metres left to fly
  Seconds expiresAt = 0;  // pickups: when it disappears; 0 otherwise
  Seconds lasts = 0;      // pickups: its whole time on the ground (the ring drains by expiresAt against it)
  Seconds buffLasts = 0;  // pickups: how long its buff holds once taken (the label)
  bool dropped = false;   // pickups: dropped by an Operative (its ring is dashed)

  Bar bar;
  Ring ring;
};

enum class StructureStatus : std::uint8_t { Up, Down, Destroyed };

struct Structure {
  EntityId id = kNoEntity;
  Text mapId;
  Team team = Team::A;
  Relation relation = Relation::Neutral;
  Text kind;  // outer, middle, gate, core
  Text lane;
  Vec2 pos;
  float radius = 0.f;
  float attackRange = 0.f;
  StructureStatus status = StructureStatus::Up;
  bool vulnerable = false;
  Seconds backOnlineAt = 0;  // a downed Gate: when it comes back; 0 otherwise
  bool visible = false;      // whether the viewer's team sees it right now; integrity is known only then
  float integrity = 0.f;
  float maxIntegrity = 0.f;
  EntityId targetId = kNoEntity;
  /** Where it aims (unit vector in map space); valid while `targetId` is set and seen. */
  Vec2 aim{0.f, 1.f};
  /**
   * How strongly its range ring is shown on the ground: 0 not at all, 0.3 while the own Operative is within its
   * range + 4 m (an enemy structure), 0.95 while it targets the own Operative (the aim line is drawn then too).
   */
  float rangeShown = 0.f;
  /** A shot of this structure is in flight or winding up (its warning on the target is a beat, see events.h). */
  Action action;
  Bar bar;
};

enum class ZoneKind : std::uint8_t { Zone, Telegraph, Trap, Barrier, Portal, Wall, Pickup, Smoke, Brush, TimeStop };
enum class Stops : std::uint8_t { None, All, Enemy };

struct Zone {
  EntityId id = kNoEntity;
  ZoneKind kind = ZoneKind::Zone;
  Team team = Team::Neutral;
  Relation relation = Relation::Neutral;
  Vec2 pos;
  float radius = 0.f;
  Seconds startedAt = 0;
  Seconds endsAt = 0;  // telegraph: when it hits; 0 = an aura without an end
  /** The client's own prediction of a cast's zone, ahead of the server (see Frame::entities). */
  bool predicted = false;
  bool follows = false;
  Stops stopsMove = Stops::None;
  Stops stopsShots = Stops::None;
  EntityId sourceId = kNoEntity;
  Text program;
};

enum class CampState : std::uint8_t { Unknown, Up, Cleared };

/** A neutral camp as the viewer's team remembers it (objectives.ts CampMemory): the mark on the ground and the minimap. */
struct Camp {
  Text id;
  Text type;  // discs, hounds, strays, vendor
  Text buff;  // ESCORT, BITE, OVERCLOCK or empty
  Vec2 pos;
  CampState state = CampState::Unknown;
  Seconds respawnAt = 0;  // cleared and seen: when it returns; 0 when not known
};

enum class ObjectiveType : std::uint8_t { Relay, Wrecker };

struct Objective {
  Text id;
  ObjectiveType type = ObjectiveType::Relay;
  Vec2 pos;
  float radius = 0.f;
  EntityId entityId = kNoEntity;
  bool visible = false;
  bool up = false;
  /** The Relay before its start (not `up`): when it opens, on the frame's clock; 0 once it is up or when unknown. */
  Seconds opensAt = 0;
  bool owned = false;
  Team owner = Team::Neutral;
  Relation ownerRelation = Relation::Neutral;
  /** The Relay after a capture: until when nobody can take it; 0 when it can be taken. */
  Seconds lockedUntil = 0;
  float captureRadius = 0.f;
  bool capturing = false;
  Relation capturingRelation = Relation::Neutral;
  float captureProgress = 0.f;
  Seconds respawnAt = 0;
  Text lane;
};

}  // namespace cl::view
