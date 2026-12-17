// Movement: path following, separation of bodies, circle collision against walls, and a stuck guard.
#pragma once

#include "base/base.h"
#include "sim/context.h"
#include "sim/types.h"
#include "sim/world/grid.h"

namespace cl::sim {

/** Plans a route to the point (A* with a straight-line shortcut). Returns false if there is none. */
bool setGoal(base::Ref<MatchContext> ctx, base::Ref<World> world, base::Ref<Entity> e, double x, double y);

/** Walks straight at a nearby point without planning; walls are handled by collision and the stuck guard. */
void steerTo(base::Ref<Entity> e, double x, double y);

void stopMoving(base::Ref<Entity> e);

bool isMoving(base::Ref<Entity> e);

/** Pushes a circle out of blocked cells. */
void resolveWalls(base::Ref<Grid> grid, base::Ref<Entity> e);

void moveUnits(base::Ref<MatchContext> ctx, base::Ref<World> world);

}  // namespace cl::sim
