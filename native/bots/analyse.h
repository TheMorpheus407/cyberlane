// Reads a Program definition the way a player reads it before using it: what a cast must name, how far and in
// what shape it reaches, and what it does (damage, control, protection, movement). The generic tactic
// (tactic.ts) decides from this alone, so that a bot can play any legal build, not only hand-written ones.
//
// The input is the compiled form of a public definition (`Preview.validate`): the same data every client has.
#pragma once

#include <string>

#include "base/base.h"
#include "sim/programs/types.h"

namespace cl::bots {

/** Shape of the delivery that decides where a cast has to be aimed. */
CL_ENUM(Shape, none, target, line, lineArea, cone, circle, nova, attack, global, trap);

CL_ENUM(PlayKind, active, passive, channel, toggle);
CL_ENUM(PlayAim, none, enemy, ally, point);
CL_ENUM(PlayMove, none, aim, target, away);

struct Play {
  std::string id;
  PlayKind kind;
  /** What a cast command must name, and the range and classes of a unit-targeted cast. */
  PlayAim aim;
  double castRange;
  base::Array<std::string> castClasses;
  bool groundMobility;
  double windup;
  /** Seconds the owner stands still for a channel; 0 otherwise. */
  double channel;
  double bandwidth;
  double energy;
  double integrity;
  /** Credits one use costs. */
  double credits;
  double maxCharges;
  /** The delivery that carries the hostile part: its shape and geometry in metres, seconds and metres per second. */
  Shape shape;
  /** Largest distance from the owner at which the hostile part can touch a unit. */
  double reach;
  double radius;
  double width;
  double speed;
  /** Seconds between the end of the wind-up and the hit of a ground circle. */
  double delay;
  /** Classes the hostile part touches. */
  base::Array<std::string> affects;
  /** Touches several units at once (areas, piercing shots, zones). */
  bool multi;
  /** Rough damage to one unit per use, with the owner's stats at the time of reading. */
  double damage;
  /** Seconds of control on the unit hit: cannot act (stun, knock-up), cannot walk (root), and slow as share x seconds. */
  double stun;
  double root;
  double slow;
  /** Metres the unit is pushed away or pulled in. */
  double push;
  double pull;
  /** Other hostile riders without a number of their own here (debuff, reveal, stacks). */
  bool rider;
  /** The damage needs the target at or below this share of its Integrity (execute, cnd.hp below); 0 = no condition. */
  double needsLow;
  /** Helpful part on the owner or an ally. */
  double heal;
  double shield;
  /** A timed bonus to attacks (Weapon Power, Fire Rate, empowered attacks) or other stats. */
  bool attackBuff;
  bool statBuff;
  bool haste;
  /** Helpful effects can be put on an ally. */
  bool ally;
  /** Movement of the owner: where it goes and how far. Blinks ignore roots and walls. */
  PlayMove move;
  double moveDistance;
  bool blink;
  /** Takes the owner to its base. */
  bool teleport;
  /** Commandeers or bribes a neutral camp monster. */
  bool neutralControl;
  /** Has a hostile part at all. */
  bool hostile;
};
CL_FIELDS(Play, id, kind, aim, castRange, castClasses, groundMobility, windup, channel, bandwidth, energy, integrity, credits, maxCharges, shape,
          reach, radius, width, speed, delay, affects, multi, damage, stun, root, slow, push, pull, rider, needsLow, heal, shield, attackBuff,
          statBuff, haste, ally, move, moveDistance, blink, teleport, neutralControl, hostile);

struct OwnerStats {
  double weaponPower;
  double compute;
  double maxIntegrity;
  base::Opt<double> fireRate = base::none;
  base::Opt<double> attackRange = base::none;
  base::Opt<double> projectileSpeed = base::none;
  base::Opt<double> critChance = base::none;
  base::Opt<double> lifesteal = base::none;
  base::Opt<double> kineticPen = base::none;
  base::Opt<double> techPen = base::none;
  base::Opt<double> regen = base::none;
  base::Opt<double> plating = base::none;
  base::Opt<double> firewall = base::none;
  base::Opt<double> radius = base::none;
  base::Opt<double> resilience = base::none;
  base::Opt<double> healPower = base::none;
  base::Opt<double> moveSpeed = base::none;
  base::Opt<double> visionRange = base::none;
  base::Opt<double> bandwidth = base::none;
  base::Opt<double> bandwidthRegen = base::none;
  base::Opt<double> energy = base::none;
  base::Opt<double> energyRegen = base::none;
  base::Opt<double> rechargeHaste = base::none;
};
CL_FIELDS(OwnerStats, weaponPower, compute, maxIntegrity, fireRate, attackRange, projectileSpeed, critChance, lifesteal, kineticPen, techPen, regen,
          plating, firewall, radius, resilience, healPower, moveSpeed, visionRange, bandwidth, bandwidthRegen, energy, energyRegen, rechargeHaste);

/** What one compiled Program is for, in the terms the tactic decides by. */
base::Ref<Play> analyse(base::Ref<sim::CompiledProgram> prog, base::Ref<OwnerStats> stats);

}  // namespace cl::bots
