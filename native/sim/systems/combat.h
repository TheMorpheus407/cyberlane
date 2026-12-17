// Basic attacks: launching them, and projectiles in flight.
#pragma once

#include "base/base.h"
#include "sim/context.h"
#include "sim/types.h"

namespace cl::sim {

/**
 * Every unit whose attack is ready and whose target stands in range attacks. A melee hit is queued for this
 * tick; a ranged attack becomes a projectile. The damage amount is fixed at launch; mitigation applies on impact.
 * Decision: a basic attack reads the attacker's stats when it is launched.
 */
void fireAttacks(base::Ref<MatchContext> ctx, base::Ref<World> world);

/**
 * Basic attacks are targeted, not projectiles: once released, a shot follows its target
 * until it hits. Distance, leaving attack range, sight, dashes, blinks and the attacker's death do not end it,
 * and nothing that treats projectiles applies to it (projectile barriers, Walls and Enclosures that stop shots,
 * sidestepping). Only the target ends it: its death or removal, or its being untargetable or in stasis when
 * the shot would move. The entity in flight is what the views show of the attack. Shots of Programs carry an
 * `obj`, are moved by programs/objects.ts and stay projectiles.
 */
void moveProjectiles(base::Ref<MatchContext> ctx, base::Ref<World> world);

}  // namespace cl::sim
