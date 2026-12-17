// Charges instead of cooldowns (spec v3 section 7). Every Program holds up to N charges and one number, `fill`,
// that counts toward the next one. Recharge sources are blocks (`rch.*`); each turns events of the match into
// fill. This file routes the events to the sources of the right player.
#pragma once

#include <string>
#include "base/base.h"

namespace cl::sim {

struct Entity;
struct Player;
struct Activation;
struct CompiledProgram;
struct ProgramState;
struct Rt;

/** True when a Program accelerates cooldowns/recharges (`cd.reduce`, `cd.reset`, or `st.boost` recharge). */
bool programHasCooldownAccel(base::Ref<CompiledProgram> prog);

/** True when a Program recharges from Program hits (`rch.hit` with `with: "program"` or `"any"`). */
bool programHasHitRecharge(base::Ref<CompiledProgram> prog);

CL_ENUM(RechargeEventType, tick, hit, lastHit, takedown, damageTaken, catch_);

struct RechargeEvent {
  RechargeEventType type;
  /** The Operative whose Programs may recharge. */
  base::Ref<Entity> owner;
  /** Class of the other unit, as recharge sources name it; "" if it has none. */
  std::string cls;
  /** damageTaken: Integrity lost. hit: 1. */
  double amount;
  /** hit: the hit was a basic attack (otherwise an active Program hit). */
  bool viaAttack;
  /** catch, hit: the Program involved, or "". */
  std::string programId;
  /** hit: true when the hitting Program itself recharges from Program hits. */
  bool fromHitRecharge;
  /** hit: the Activation of a Program cast, used to cap AoE hits to one hit per cast per source. */
  base::Null<base::Ref<Activation>> act;
};
CL_FIELDS(RechargeEvent, type, owner, cls, amount, viaAttack, programId, fromHitRecharge, act);

/** Adds progress toward the next charge. Nothing is banked beyond the maximum. */
void addFill(base::Ref<ProgramState> ps, double gain);

/** Offers an event to every recharge source of every Program of a player. */
void recharge(base::Ref<Rt> rt, base::Ref<Player> player, base::Ref<RechargeEvent> ev);

/** Once per tick: the sources that run on time, on standing still, on cover and on distance walked. */
void tickCharges(base::Ref<Rt> rt);

/** A direct hit by a player's basic attack or active Program landed on `cls`. */
void noteHit(base::Ref<Rt> rt, double seat, std::string cls, bool viaAttack, std::string programId, bool fromHitRecharge = false,
             base::Null<base::Ref<Activation>> act = base::none);

/** Rolling 15 s burst ceiling and 60 s sustained ceiling of post-haste Integrity lost credited toward `rch.damage_taken`. */
inline constexpr double DAMAGE_TAKEN_RECHARGE_BURST_LIVES = 0.35;

inline constexpr double DAMAGE_TAKEN_RECHARGE_LIVES_PER_MINUTE = 0.9;

/** A player's Operative lost actual Integrity (after shields) to a unit of class `cls`. */
void noteDamageTaken(base::Ref<Rt> rt, double seat, std::string cls, double amount);

/** A player dealt the killing blow to a unit of class `cls`. */
void noteLastHit(base::Ref<Rt> rt, double seat, std::string cls);

/** A player took part in the death of an enemy Operative (kill or assist). */
void noteTakedown(base::Ref<Rt> rt, double seat);

/** A returning shot reached its owner. */
void noteCatch(base::Ref<Rt> rt, double seat, std::string programId);

}  // namespace cl::sim
