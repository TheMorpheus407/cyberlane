// Casting validation, wind-ups, channels, toggles, standing upkeep, and Program equipping/granting.
#pragma once

#include "base/base.h"
#include "sim/programs/runtimeTypes.h"
#include "sim/programs/types.h"
#include "sim/types.h"

namespace cl::sim {

/** Cast command input shape. */
struct CastCommand {
  std::string program;
  /** Handle of the unit to cast on, from the player's own view. */
  base::Opt<double> target = base::none;
  /** Aim point: where to shoot at, where to place, where to go. */
  base::Opt<double> x = base::none;
  base::Opt<double> y = base::none;
};
CL_FIELDS(CastCommand, program, target, x, y);

/**
 * Gives a player Programs that a rule owns (the Programs of a camp buff). They run like bought ones: always-on
 * parts start now, triggers fire, statuses and damage carry their lineage. They are not in the build, cannot be
 * cast, have no price, and start with their charges full. Returns their run-time states for `revokePrograms`.
 */
base::Array<base::Ref<ProgramState>> grantPrograms(base::Ref<Rt> rt, base::Ref<Player> player, base::Array<base::Ref<CompiledProgram>> compiled);

/** Takes granted Programs away again: their always-on statuses, zones and Sensors end; what is under way stays. */
void revokePrograms(base::Ref<Rt> rt, base::Ref<Player> player, base::Array<base::Ref<ProgramState>> states);

/**
 * Replaces a player's equipped Programs after a transaction.
 * A rebuild keeps charges only under the same id with unchanged charges block and structural skeleton, scaling
 * banked progress by price ratio so upgrading capability never mints pre-charged power.
 */
void equipPrograms(base::Ref<Rt> rt, base::Ref<Player> player, base::Array<base::Ref<CompiledProgram>> compiled);

void cancelCasting(base::Ref<Rt> rt, base::Ref<Player> player, std::string reason);

/** Ends a channel because its owner chose to do something else (move, attack, stop, cancel). */
void interruptByOwner(base::Ref<Rt> rt, base::Ref<Player> player);

/**
 * Checks a cast command against the rules and, if it is legal, spends the charge and the cost and starts the
 * cast. Returns null if the cast was accepted, otherwise the reason for the refusal.
 */
base::Null<std::string> castProgram(base::Ref<Rt> rt, double seat, base::Ref<CastCommand> cmd);

void updateCasting(base::Ref<Rt> rt, base::Ref<Player> player, base::Ref<Entity> e);

void updateStanding(base::Ref<Rt> rt, base::Ref<Player> player, base::Ref<Entity> e, base::Array<base::Ref<ProgramState>> list);

}  // namespace cl::sim
