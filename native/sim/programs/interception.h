// Projectiles against the field objects that stop them: projectile barriers (def.projectile_block) and the
// Walls and Enclosures whose `stopsShots` property says so (programs/blocking.ts).
#pragma once

#include "base/base.h"
#include "sim/types.h"

namespace cl::sim {

/**
 * True when a field object stops a projectile of `projTeam` on the segment (x0,y0)->(x1,y1). A destructible
 * object is worn by `damage` and breaks at 0. `targetId` is the entity a homing projectile flies at: a shot
 * aimed at a wall segment reaches that segment instead of being swallowed by it.
 */
bool stopsProjectile(base::Ref<World> world, double projTeam, double targetId, double x0, double y0, double x1, double y1, double projRadius,
                     double damage);

/** True when a Wall or Enclosure segment stops the walking, dashing or pushed body of a unit of `team`. */
bool stopsBody(base::Ref<Entity> wall, double team);

}  // namespace cl::sim
