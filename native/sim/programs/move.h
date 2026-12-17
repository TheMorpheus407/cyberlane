// Displacement: dashes, leaps, blinks, pushes and pulls. A displacement in progress replaces the unit's own
// walking (systems/movement.ts); it is a fixed number of ticks at a fixed step, so it is exact and replayable.
#pragma once

#include "base/base.h"
#include "sim/programs/types.h"
#include "sim/types.h"

#include <tuple>

namespace cl::sim {

/**
 * Starts moving `e` by `distance` metres along the unit vector (ux, uy) at `speed` metres per second.
 * A dash or a push is stopped by walls as any body is; a leap ignores them and must be given a legal landing.
 * `towardId` is the unit a dash or grapple closes in on; `own` is true for a movement of the unit's own Program
 * (see endOrders).
 */
void displace(base::Ref<Rt> rt, base::Ref<Entity> e, double ux, double uy, double distance, double speed, double kind, double towardId = 0,
              bool own = false);

/** A push or pull: the same movement, and the unit cannot act while it lasts. Enforces objective immunities and camp leash. */
void push(base::Ref<Rt> rt, base::Ref<Entity> e, double ux, double uy, double distance, double speed);

/**
 * If the aim is blocked, try the remaining range beyond it (blink and leap) before searching back toward the unit.
 */
std::tuple<double, double> landingPoint(base::Ref<Rt> rt, base::Ref<Entity> e, double tx, double ty, double remaining = 0);

/**
 * Puts a unit somewhere at once, drops its route, and refreshes its visibility at the destination. `own` is true
 * for a movement of the unit's own Program: a walk ordered from its cast on goes on from the landing point.
 */
void relocate(base::Ref<Rt> rt, base::Ref<Entity> e, double x, double y, bool own = false);

}  // namespace cl::sim
