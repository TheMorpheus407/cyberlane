// When an Operative's basic attack starts (the rule: a started attack goes through). Range decides
// whether an attack starts; a started attack is released when the attack is ready, wherever its target has gone
// by then, and the Operative stands for it instead of following (orders.ts). It starts ATTACK_WINDUP_TICKS
// before the attack is ready, or at once if the attack is ready already, so the cadence stays as it was.
#pragma once

#include "base/base.h"
#include "sim/types.h"

namespace cl::sim {

/** Ticks from the start of an Operative's basic attack to its release; the client's wind-up plays inside them. */
inline constexpr double ATTACK_WINDUP_TICKS = 7;

/**
 * The target of the Operative's started attack, if it has one. A started attack belongs to the attack order it
 * was started under (a new order or another target ends it unreleased) and lasts while its target can be
 * attacked; range and sight do not end it.
 */
base::Opt<base::Ref<Entity>> swingOf(base::Ref<World> world, base::Ref<Entity> e);

/**
 * True if the Operative releases its attack at its order's target this tick. Starts the attack when it may: an
 * attack order, the target in range, at most ATTACK_WINDUP_TICKS before the attack is ready. Being kept from
 * attacking (`blocked`: stunned, disarmed, its own Program wind-up, pushed) ends a started attack unreleased.
 */
bool swingReleases(base::Ref<World> world, base::Ref<Entity> e, bool blocked);

}  // namespace cl::sim
