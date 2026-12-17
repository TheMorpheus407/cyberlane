// Combat, expiry, cleanse, stealth, echo, and revive hooks operating on `world.statuses`.
#pragma once

#include "base/base.h"
#include "sim/programs/runtimeTypes.h"
#include "sim/programs/types.h"
#include "sim/types.h"

namespace cl::sim {

/**
 * Factor on the damage a unit takes while it is vulnerable (st.vulnerable): 1 plus the strongest share among
 * its statuses of that kind. Called by the damage step only for units that carry the flag.
 */
double vulnerability(base::Ref<Rt> rt, base::Ref<Entity> target);

/**
 * Shields take damage before Integrity, oldest shield first, whatever the damage type (v2 section 10: Override
 * bypasses Plating and Firewall only). Returns the damage that is left.
 */
double absorb(base::Ref<Rt> rt, base::Ref<Entity> target, double amount);

/**
 * One pass over all statuses per tick: ends what has run out or lost its unit, and returns the statuses whose
 * pulse is due (damage and healing over time), which the caller resolves through their blocks.
 */
void expireStatuses(base::Ref<Rt> rt, base::Array<base::Ref<Status>> due);

/**
 * Spell shield (def.spell_shield): negates one hostile Program/Daemon activation hitting `target`, including every
 * sibling effect of that same activation resolving on the same tick. Returns true if the effect was blocked.
 */
bool consumeSpellShield(base::Ref<Rt> rt, base::Ref<Entity> target, base::Ref<Exec> x);

/**
 * Basic-attack evasion/block (def.evasion): returns true if an incoming basic attack misses. Status value 0 means
 * unlimited evasion for the duration; value > 0 counts remaining blocked attacks.
 */
bool consumeEvasion(base::Ref<Rt> rt, base::Ref<Entity> target);

CL_ENUM(CleanseStatusesScope, cc, all);

/**
 * Cleanse (def.cleanse): removes hostile CC (never airborne, suppress, or stasis) and, with scope "all", hostile
 * debuffs, vulnerabilities, DoTs, reveals, healing reductions, echoes, stuck fuses, and enemy marks.
 */
double cleanseStatuses(base::Ref<Rt> rt, base::Ref<Entity> target, CleanseStatusesScope scope);

/** Scales incoming healing by the target's active st.heal_reduction (0..0.85). */
double applyHealCut(base::Ref<Entity> target, double amount);

CL_ENUM(BreakStealthReason, act, damage);

/**
 * Breaks stealth/camouflage/disguise on hostile action (attacking or casting) or breaks disguise on taking damage.
 * Re-derives stats immediately so same-tick vision and events see the revealed state.
 */
void breakStealth(base::Ref<Rt> rt, base::Ref<Entity> e, BreakStealthReason reason);

/** Feeds post-mitigation Integrity damage into active dmg.echo marks on `target`. */
void recordEchoDamage(base::Ref<Rt> rt, base::Ref<Entity> target, double attackerId, double attackerTeam, double dealt, bool fromEcho);

/**
 * Intercepts lethal damage if `target` holds an active `def.revive` status: prevents death completely (no kill/assist
 * bounty, no death count, no trg.on_death), places target in `reviving` stasis for `delay`, then restores `hpPct`.
 */
bool tryRevive(base::Ref<Rt> rt, base::Ref<Entity> target);

struct ForcedControlWorld {
  base::Array<base::Ref<Status>> statuses;
};
CL_FIELDS(ForcedControlWorld, statuses);

CL_ENUM(ForcedControlResultKind, taunt, forced_attack, fear, charm);
struct ForcedControlResult {
  ForcedControlResultKind kind;
  double sourceId;
  double casterSeat;
  double casterTeam;
};
CL_FIELDS(ForcedControlResult, kind, sourceId, casterSeat, casterTeam);

/** Active forced-movement status on `e` (taunt, forced_attack, charm or fear), or null. */
base::Null<base::Ref<ForcedControlResult>> forcedControl(base::Ref<ForcedControlWorld> world, base::Ref<Entity> e);

/** True if the unit cannot act at all right now: stunned, airborne, sleeping, suppressed, in stasis, or being pushed around. */
bool disabled(base::Ref<Entity> e);

}  // namespace cl::sim
