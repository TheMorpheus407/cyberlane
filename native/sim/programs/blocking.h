// What a Program-built field object stops (blocking is an effect one buys).
// Two properties, movement and projectiles, each with the same three states; a Wall or an Enclosure carries
// both, a projectile barrier is the fixed case (nothing, enemy), every other object stops nothing.
#pragma once

#include "base/base.h"
#include "sim/programs/types.h"

namespace cl::sim {

CL_ENUM(Stops, none, all, enemy);

base::Array<Stops> STOPS_VALUES();

ParamSpec STOPS_MOVE_PARAM();

ParamSpec STOPS_SHOTS_PARAM();

/** True when an object with this state stops something that belongs to `team`. */
bool stopsTeam(base::Opt<Stops> state, double objectTeam, double team);

void checkStopsSomething(base::Ref<CNode> n, base::Fn<void(std::string message)> err);

/**
 * Price multiplier of the two properties together, relative to the object that stops everyone's movement and
 * no projectile (the Wall before the ruling, factor 1). The parts add: each is paid for on its own, and the
 * pair (enemy, enemy) carries a factor on top.
 */
double stopsFactor(base::Ref<Pricer> pr, base::Ref<CNode> n);

}  // namespace cl::sim
