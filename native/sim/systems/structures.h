// Structures: order of vulnerability, the Gate cycle, the Core's fire rate, and the target rule of towers.
#pragma once

#include "base/base.h"
#include "sim/context.h"
#include "sim/types.h"

namespace cl::sim {

/**
 * Brings downed Gates back, then recomputes which structures may be damaged:
 * - a Node or Gate once every structure before it on its lane is down;
 * - the Core while at least one Gate of its team is down.
 * Also sets the Core's attack interval: slower while all of its team's Gates are down.
 */
void updateStructureState(base::Ref<MatchContext> ctx, base::Ref<World> world);

/**
 * Towers prefer Drones. An enemy Operative that damages an allied Operative while standing in range draws the
 * tower's fire (aggroId, set in the damage step) until it dies, leaves the range or drops out of sight.
 */
void updateStructureTargets(base::Ref<MatchContext> /*ctx*/, base::Ref<World> world);

/** Called for every damage instance an Operative deals to an enemy Operative. */
void noteOperativeAggression(base::Ref<World> world, base::Ref<Entity> attacker, base::Ref<Entity> victim);

}  // namespace cl::sim
