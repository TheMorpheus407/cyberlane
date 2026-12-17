// Drones: waves on a schedule, target choice, and walking the lane route.
#pragma once

#include "base/base.h"
#include "sim/content/data.h"
#include "sim/context.h"
#include "sim/types.h"

namespace cl::sim {

void updateDrones(base::Ref<MatchContext> ctx, base::Ref<World> world);

// Creates one Drone of a lane at a position. Its strength follows the match time (optional growth).
base::Ref<Entity> createDrone(base::Ref<MatchContext> ctx, base::Ref<World> world, double team, double lane, DroneType type, double x, double y);

/** How far along a route a point is: the arc length of the point of the route nearest to it. */
double routeProgress(base::Array<double> route, double x, double y);

/**
 * Wave rule `reinforceFrontShare`: true if the team's next wave on the lane is reinforced, because an enemy
 * Drone of that lane has come further down the lane than the given share of its length (0.5 is the middle).
 * Read when the wave is created, from positions everybody can see.
 */
bool reinforced(base::Ref<MatchContext> ctx, base::Ref<World> world, double team, double lane);

/** Number of siege Drones in a team's wave: one every n-th wave, plus reinforcement while the enemy Gate is down. */
double siegeCount(base::Ref<MatchContext> ctx, base::Ref<World> world, double team, double lane, double waveNumber);

void spawnWaves(base::Ref<MatchContext> ctx, base::Ref<World> world);

}  // namespace cl::sim
