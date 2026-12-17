// Lane Drones defend their Operatives (when an enemy attacks an Operative, its Drones focus the attacker). An
// enemy Operative that damages an Operative draws the fire of that Operative's lane Drones around it for a
// while, the genre's call for help; towers do the same (structures.ts). Every hit renews the call. It ends early
// when the attacker leaves a Drone's leash or stops being a target the Drone may fight, and the Drone then marches
// on from where it is (drones.ts).
#pragma once

#include "base/base.h"
#include "sim/context.h"
#include "sim/types.h"

namespace cl::sim {

/** Seconds a called Drone stays on the attacker after the attacker's last hit. */
inline constexpr double DRONE_AGGRO_SECONDS = 3;

/**
 * A Drone fights what it can shoot from where it stands or walk at in a straight line. A unit behind a wall is
 * no target for it: walking at it would leave the Drone standing at the wall, and a way round would lead it off
 * its lane. A structure stands in its own footprint, and the Drone is in range before it reaches those cells.
 */
bool reachable(base::Ref<MatchContext> ctx, base::Ref<Entity> d, base::Ref<Entity> t);

/**
 * `attacker` damaged `victim`, Operatives of two teams: the victim's lane Drones that have it within their
 * acquisition range (centre to edge) take the attacker for DRONE_AGGRO_SECONDS.
 */
void callForHelp(base::Ref<MatchContext> ctx, base::Ref<World> world, base::Ref<Entity> attacker, base::Ref<Entity> victim);

/**
 * The attacker a Drone answers a call for, while the call lasts and the attacker is a target the Drone may fight
 * within `leash` metres (edge); otherwise the call is over and the result undefined.
 */
base::Opt<base::Ref<Entity>> calledTarget(base::Ref<MatchContext> ctx, base::Ref<World> world, base::Ref<Entity> d, double leash);

}  // namespace cl::sim
