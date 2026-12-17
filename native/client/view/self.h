// The viewer's own Operative and seat: what only the player knows and what the player's hands are doing right now
// (the order, the route, the aim of a cast being placed). The drawn body is also in Frame::entities, found by
// Self::entity; this adds what the HUD's own panels and the aim indicators on the ground read (SelfView).
#pragma once

#include "client/view/entities.h"
#include "client/view/types.h"

namespace cl::view {

enum class Order : std::uint8_t { None, Move, Attack, AttackMove };
enum class OrderMark : std::uint8_t { None, Move, AttackMove, Refused };

/** Why a slot cannot be cast right now, as the short band on the slot words it. */
enum class SlotLock : std::uint8_t { None, NoCharge, NoBandwidth, NoEnergy, NoIntegrity, NoCredits, Disabled, OutOfRange, Busy };

struct TipFact {
  Text label;
  Text value;
};
struct TipLine {
  int depth = 0;
  Text text;
};

/** A Program's tooltip (hud/programTip.ts, programs/describe.ts). */
struct ProgramTip {
  Text name;
  Text summary;
  List<TipFact> facts;
  List<TipLine> lines;
  Text note;  // the Uplink's: "Every Operative has it from the start: ..."
};

/** One Program slot as the action bar shows it (ProgramStateView plus what the client knows about casting it). */
struct ProgramSlot {
  int slot = 0;  // 0-based position on the action bar; the Uplink is the last entry with `uplink` set
  bool uplink = false;
  Text key;   // the key's label
  Text tint;  // kinetic, tech, override or empty: tints the icon
  SlotLock lock = SlotLock::None;
  Text chargeTime;  // "4s"; empty when a charge is ready
  Text cost;        // the cost strip, worded: "30 BW", "30 BW +", "Uplink"
  int stages = 1;   // recast: how many stages the Program has
  Seconds stageStartedAt = 0;
  Seconds castAt = 0;  // when its last cast was sent: the slot flashes for 0.26 s
  ProgramTip tip;
  Text id;  // Program id in the own build; empty for an empty slot
  Text name;
  Text icon;  // icon id (content/program-icons.json)
  AimShape shape = AimShape::None;
  float range = 0.f;   // metres from the caster's edge; 0 = unlimited or unaimed
  float width = 0.f;   // line: width in metres
  float angle = 0.f;   // cone: full angle in radians
  float radius = 0.f;  // circle: radius in metres
  int charges = 0;
  int maxCharges = 0;
  float fill = 0.f;           // progress toward the next charge, 0..1
  Seconds chargeReadyAt = 0;  // when the next charge arrives; 0 = full, or the charge comes from anything but time
  int stage = 0;              // recast: stage that can be cast next (0 = none pending)
  Seconds stageEndsAt = 0;
  bool on = false;  // toggle
  float bandwidthCost = 0.f;
  float energyCost = 0.f;
  float integrityCost = 0.f;
  float creditsCost = 0.f;
  /** Can be cast right now; if not, `blocked` says why in the rules' words (no charge, silenced, no bandwidth). */
  bool ready = false;
  Text blocked;
  /** The player pressed it while it could not go; it is queued to fire when it can (castQueue). */
  bool queued = false;
  bool borrowed = false;  // a temporary definition in this slot
};

/** The aim of a cast or an attack-move the player is placing: the indicator on the ground. */
struct AimIndicator {
  bool shown = false;
  int slot = -1;  // Program slot, -1 for an attack-move or attack-range display
  AimShape shape = AimShape::None;
  Vec2 from;  // the caster
  Vec2 to;    // the aim point, clamped to what the Program allows
  float range = 0.f;
  float width = 0.f;
  float angle = 0.f;
  float radius = 0.f;
  /** The cast would be accepted as aimed (in range, a valid target under the pointer). */
  bool valid = false;
  EntityId snapTarget = kNoEntity;  // the unit the aim would take
};

struct Self {
  EntityId entity = kNoEntity;
  Seat seat = kNoSeat;
  Team team = Team::A;
  bool alive = false;
  Seconds respawnAt = 0;  // 0 while alive

  Meter integrity;
  Meter bandwidth;
  Meter energy;
  float shield = 0.f;
  float compute = 0.f;
  float credits = 0.f;
  float buildPrice = 0.f;
  int revision = 0;  // build revision a commit binds to

  // The stats panel (SelfView, same units).
  float attackDamage = 0.f;
  float attackRange = 0.f;
  float attackInterval = 0.f;  // seconds between attacks
  Seconds attackReadyAt = 0;
  float moveSpeed = 0.f;
  float visionRange = 0.f;
  float plating = 0.f;
  float firewall = 0.f;
  float projectileSpeed = 0.f;
  float resilience = 0.f;
  float critChance = 0.f;
  float lifesteal = 0.f;
  float kineticPen = 0.f;
  float techPen = 0.f;
  float healPower = 0.f;
  float rechargeHaste = 0.f;

  bool inBase = false;
  bool inCover = false;
  bool hidden = false;
  bool canShop = false;

  // What the player's hands are doing.
  Order order = Order::None;
  EntityId targetId = kNoEntity;
  /** The remaining route, the next waypoint first; empty while standing. */
  List<Vec2> route;
  /** Where the last move or attack-move order points (the marker on the ground), with the time it was given. */
  bool hasOrderPoint = false;
  Vec2 orderPoint;
  Seconds orderAt = 0;
  /** What kind of marker the order shows: a move, an attack-move, or a refused order (red). */
  OrderMark orderMark = OrderMark::None;
  /** An attack order on a unit or structure: the marker is a ring closing on this target (kNoEntity for none). */
  EntityId orderTarget = kNoEntity;
  AimIndicator aim;

  List<ProgramSlot> programs;
};

}  // namespace cl::view
