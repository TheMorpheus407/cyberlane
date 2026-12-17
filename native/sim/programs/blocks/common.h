// Parameter specs, runtime factories, and price helpers shared by several blocks.
#pragma once

#include "base/base.h"
#include "sim/programs/runtimeTypes.h"
#include "sim/programs/types.h"

#include <string>
#include <tuple>

namespace cl::sim {

/** Target classes a recharge source can count (spec v3 section 7). */
base::Array<std::string> RECHARGE_CLASSES();

ParamSpec ENEMY_ONLY();

ParamSpec ALLY_ONLY();

ParamSpec SIDE();

ParamSpec AFFECTS();

ParamSpec seconds(double min, double max, std::string doc, base::Opt<double> def = base::none);

ParamSpec metres(double min, double max, std::string doc, base::Opt<double> def = base::none);

/** Slot for what happens to each unit a delivery hits. */
base::Ref<SlotSpec> unitSlot(std::string doc, bool required = false);

/** Slot for things that happen at a place, without a unit. */
base::Ref<SlotSpec> placeSlot(std::string doc);

/** Duration of a status in ticks: its seconds, or without end when an always-on passive or a toggle holds it. */
double holdTicks(base::Ref<Rt> rt, base::Ref<FxCtx> c, double secs);

// ---- pricing ----------------------------------------------------------------------------------------------------

/** Value of being able to reach a unit at `range` metres, relative to the reference range. */
double reach(base::Ref<Pricer> pr, double range);

/** Weight of a delivery of which the share `safe` cannot be dodged: the rest counts as pressure only. */
double dodgeWeight(base::Ref<Pricer> pr, double safe);

/**
 * Share of an instant area that lands under perfect dodging. The target stands `exit` metres from the nearest
 * edge and learns of the hit `warning` seconds before it: it needs exit / speed plus its reaction time.
 */
double areaSafe(base::Ref<Pricer> pr, double exit, double warning);

/**
 * Expected number of units of value inside an area of `area` square metres, the intended one included. Never
 * more than the mode has enemy Operatives: an area in a duel is priced for one.
 */
double areaTargets(base::Ref<Pricer> pr, double area);

/** Further units of value beyond the first that a delivery is priced for: capped by the coefficient and by the mode. */
double extraTargets(base::Ref<Pricer> pr, double wanted);

/**
 * Target-class factor (invariant: Target classes).
 * An effect's price never falls when target classes are changed or narrowed (`affects` never grants a discount);
 * touching waves or structures adds non-negative `pve` and `siege` value on top.
 */
double affectsFactor(base::Ref<Pricer> /*pr*/, base::Ref<CNode> /*n*/);

/**
 * How much more a point of Integrity is worth on this build than on the regulation Operative: damage meets
 * Plating and Firewall before it meets Integrity, so every point healed or shielded undoes more incoming damage
 * the better the build is armoured. Heals and shields are priced with it, as Integrity itself is (the defence
 * term is a product of Integrity and defences).
 */
double armourFactor(base::Ref<Pricer> pr);

/** True if a delivery touches enemy structures. */
bool touchesStructures(base::Ref<CNode> n);

/** True if a delivery touches enemy units that do not dodge: Drones and camps. */
bool touchesWaves(base::Ref<CNode> n);

/**
 * Expected number of Drones' worth of damage that one hit of an area of `area` square metres deals on a wave.
 * Under the wave rule `areaDroneHits` an area has that many Drones' worth of damage for the Drones it touches,
 * however many they are, and the price follows the rule.
 */
double areaDrones(base::Ref<Pricer> pr, double area);

/** The same environment with every weight multiplied by `f` (conditions, repetitions, drawbacks of a cast). */
base::Ref<PriceEnv> scale(base::Ref<PriceEnv> env, double f);

/**
 * Environment for one branch (`then` or `else`) of a condition block: floors every branch at `conditionFloor`,
 * floors cumulative nested condition discounts at `conditionFloor`, and refuses double-discounting duplicate
 * ancestor conditions.
 */
base::Ref<PriceEnv> branchEnv(base::Ref<Pricer> pr, base::Ref<PriceEnv> env, double rawProb, std::string key);

/**
 * Environment for the children of a delivery. `safe` is the share that cannot be dodged and `units` the expected
 * number of units of value (Operatives); `waveUnits` is the number of Drones it reaches when used on a wave.
 * Drones do not dodge, so their part carries no reliability factor.
 */
base::Ref<PriceEnv> deliver(base::Ref<Pricer> pr, base::Ref<CNode> n, base::Ref<PriceEnv> env, double reachValue, double safe, double units,
                            double waveUnits = 1, base::Opt<double> maxRange = base::none);

/**
 * Achievable fight uptime share (0..1) of a timed self/ally buff or defence with duration `secs`.
 * Accounts for 100%-uptime periodic timers and long-duration active buffs with smooth saturation toward 1.0.
 */
double buffUptime(base::Ref<Pricer> pr, double secs, base::Ref<PriceEnv> env);

/**
 * Seconds of a status that one application really adds. Below one refresh cycle every second counts in full;
 * beyond it, extra duration still lingers after disengaging or switching targets with smooth diminishing returns.
 */
double appliedSeconds(base::Ref<Pricer> pr, double secs, base::Ref<PriceEnv> env);

/** Smooth mobility speed factor: exact `slowShare + (1 - slowShare) * (speed / 30)` below 30 m/s and strictly increasing above. */
double speedFactor(double speed, double slowShare);

/** Smooth area coverage ease multiplier so wider areas strictly raise price even in 1v1 when dodge safety hits 1. */
double areaEase(base::Ref<Pricer> pr, double area);

/** Homing delivery speed multiplier: instant (`speed === 0`) is 1.0, finite speeds rise smoothly with `speed` below 1.0. */
double homingSpeedMul(base::Ref<Pricer> pr, double speed);

/** C¹-smooth saturation against `cap`: exact `x` up to 85% of `cap`, then strictly increasing toward `cap`. */
double softCap(double x, double cap);

/**
 * How much of the follow-up window a control of `secs` covers, 0 to 1. Applied once it must last as long as a
 * skillshot flies; re-applied by a zone on every pulse it only needs to cover until the next pulse.
 */
double lockShare(base::Ref<Pricer> pr, base::Opt<base::Ref<PriceEnv>> env, double secs);

/** True if Drones or neutrals can stand in front of a line shot carrying hit rule `hit`. */
bool blockable(base::Ref<Pricer> pr, base::Ref<CNode> hit);

/** Share of raw damage of `type` that arrives on the reference target, with penetration and the premium for Override. */
double arrives(base::Ref<Pricer> pr, std::string type);

/** Cast-aimed ground point clamped to `range` metres from `(c.x, c.y)` when `n.atCast` is set, else `(c.x, c.y)`. */
std::tuple<double, double> aimPoint(base::Ref<CNode> n, base::Ref<FxCtx> c, double range);

CL_ENUM_NAMED(MakeForcedControlBlockCfgId, (cc_fear, "cc.fear"), (cc_charm, "cc.charm"));
CL_ENUM(MakeForcedControlBlockCfgStatus, fear, charm);
CL_ENUM(MakeForcedControlBlockCfgCoeff, fearPerSecond, charmPerSecond);

struct MakeForcedControlBlockCfg {
  MakeForcedControlBlockCfgId id;
  MakeForcedControlBlockCfgStatus status;
  MakeForcedControlBlockCfgCoeff coeff;
  std::string summary;
  std::string note;
  std::string slowDoc;
  double slowDef;
  double lockMul;
  double holdMul;
};
CL_FIELDS(MakeForcedControlBlockCfg, id, status, coeff, summary, note, slowDoc, slowDef, lockMul, holdMul);

/** Shared builder for forced-movement control blocks (`cc.fear`, `cc.charm`). */
base::Ref<BlockSpec> makeForcedControlBlock(base::Ref<MakeForcedControlBlockCfg> cfg);

CL_ENUM_NAMED(MakeAttackLockBlockCfgId, (cc_blind, "cc.blind"), (cc_disarm, "cc.disarm"));
CL_ENUM(MakeAttackLockBlockCfgStatus, blind, disarm);
CL_ENUM(MakeAttackLockBlockCfgCoeff, blindPerSecond, disarmPerSecond);

struct MakeAttackLockBlockCfg {
  MakeAttackLockBlockCfgId id;
  MakeAttackLockBlockCfgStatus status;
  MakeAttackLockBlockCfgCoeff coeff;
  std::string summary;
  std::string note;
};
CL_FIELDS(MakeAttackLockBlockCfg, id, status, coeff, summary, note);

/** Shared builder for basic-attack denial control blocks (`cc.blind`, `cc.disarm`). */
base::Ref<BlockSpec> makeAttackLockBlock(base::Ref<MakeAttackLockBlockCfg> cfg);

}  // namespace cl::sim
