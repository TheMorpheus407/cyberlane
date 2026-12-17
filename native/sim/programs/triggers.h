// Triggered Daemons: on-hit, on-program-hit, on-damage-taken, on-cast, on-kill, on-death, low-health, and deterministic rate triggers.
#pragma once

#include "base/base.h"
#include "sim/programs/runtimeTypes.h"
#include "sim/programs/types.h"
#include "sim/types.h"

namespace cl::sim {

struct FireDaemonPlace {
  double x;
  double y;
};
CL_FIELDS(FireDaemonPlace, x, y);

/**
 * Fires a triggered Daemon once, if it has a charge and can pay. `cause` is the execution whose hit set it off
 * (null for basic attacks and timers): inside one causal chain a Program enters once for free and then only as
 * often as its finite `chain` allowance says (v2 section 32).
 */
bool fireDaemon(base::Ref<Rt> rt, base::Ref<Player> player, base::Ref<ProgramState> ps, base::Null<base::Ref<Exec>> cause,
                base::Opt<base::Ref<Entity>> target, bool reflect = false, base::Opt<base::Ref<FireDaemonPlace>> place = base::none);

void fireOnCast(base::Ref<Rt> rt, base::Ref<Player> player);

CL_ENUM(FireOnKillEvent, kill, takedown, last_hit);

/** Fires trg.on_kill Daemons for `seat` when a kill, takedown, or last hit occurs. */
void fireOnKill(base::Ref<Rt> rt, double seat, FireOnKillEvent event, base::Ref<Entity> victim);

/** Fires trg.on_death Daemons at the dying Operative's position (only when death is not prevented by revive). */
void fireOnDeath(base::Ref<Rt> rt, base::Ref<Player> player, base::Ref<Entity> e);

/** Fires trg.low_health emergency Daemons when an Operative drops at or below the configured Integrity share. */
void lowHealthCheck(base::Ref<Rt> rt, base::Ref<Entity> victim);

/**
 * Called when a basic attack of an Operative has landed (damage applied or absorbed): the effects that rode on
 * the attack resolve on its target, and on-hit Daemons count the hit at full weight.
 */
void attackLanded(base::Ref<Rt> rt, base::Ref<DamageInstance> inst, base::Ref<Entity> target);

/** Called when a direct Program hit has landed: fires on-hit Daemons (via proc), trg.on_program_hit, and trg.chance. */
void programHit(base::Ref<Rt> rt, base::Ref<DamageInstance> inst, base::Ref<Entity> target);

/**
 * Called when an Operative takes damage (including damage absorbed by shields). Fires reactive Daemons
 * (`trg.on_damage_taken`) back onto the attacker. Reflected damage, damage over time and structures never fire
 * this trigger, so two reactive builds cannot loop.
 */
void damageTaken(base::Ref<Rt> rt, base::Ref<Entity> victim, base::Opt<base::Ref<Entity>> attacker, base::Ref<DamageInstance> inst);

}  // namespace cl::sim
