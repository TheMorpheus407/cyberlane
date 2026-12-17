// What block modules work with at run time: the effect queue, unit queries, amounts and damage.
// Nothing here knows a concrete block.
#pragma once

#include "base/base.h"
#include "sim/content/data.h"
#include "sim/programs/runtimeTypes.h"
#include "sim/programs/types.h"
#include "sim/types.h"

#include <string>
#include <tuple>

namespace cl::sim {

/** Largest body radius, for area queries (a Core has 3 m). */
inline constexpr double MAX_UNIT_RADIUS = 3;

/** Per-seat immediate effect resolutions allowed in a single tick. Exceeding it drops only that seat's excess. */
inline constexpr double SEAT_TICK_LIMIT = 2000;

/** Per-seat delayed events allowed in `world.fxDelayed` at once. */
inline constexpr double MAX_DELAYED_PER_SEAT = 256;

/** Whole ticks for a duration in seconds; a positive duration lasts at least one tick. */
double ticksOf(base::Ref<Rt> rt, double seconds);

/**
 * Queues one node. With no delay it resolves in the current tick, after everything queued before it; with a
 * delay it resolves that many ticks later. Effects never call each other directly.
 */
void enqueue(base::Ref<Rt> rt, base::Ref<Exec> x, double node, base::Ref<FxCtx> c, double delayTicks = 0);

/** Queues every child in a slot of `n`, each with its own copy of the context. */
void run(base::Ref<Rt> rt, base::Ref<Exec> x, base::Ref<CNode> n, std::string slot, base::Ref<FxCtx> c, double delayTicks = 0);

/** The four kinds that have a body and Integrity. */
bool isUnit(base::Ref<Entity> e);

/** A living unit by id, or undefined. */
base::Opt<base::Ref<Entity>> liveUnit(base::Ref<Rt> rt, double id);

/** The owner's Operative. It exists for the whole match, alive or not. */
base::Ref<Entity> ownerOf(base::Ref<Rt> rt, base::Ref<Exec> x);

/** Units that can carry statuses and be moved: structures cannot. */
bool controllable(base::Ref<Entity> e);

/** True for the Pit Boss Wrecker neutral objective (campId < 0), which is immune to all CC, displacement, exile, and execute. */
bool isObjectiveBoss(base::Ref<Entity> e);

/** True for the captured marching Wrecker siege mech, which resists execute, swap, banish, and heavy displacement. */
bool isMarchingWrecker(base::Ref<Entity> e);

/** Class of a unit as deliveries name it in `affects`. */
std::string classOf(base::Ref<Entity> e);

/**
 * Class of a unit as recharge sources name it, seen from a team: enemyOperative, enemyDrone, ownDrone, neutral,
 * or summon. Returns "" for everything else (e.g. structures or allied summons).
 */
std::string rechargeClass(double team, base::Ref<Entity> e);

/**
 * True if a delivery with the parameters `side` and `affects` may hit the unit. There is no friendly fire:
 * what an effect then does to the unit is filtered again by the effect itself (hostile or helpful).
 */
bool accepts(base::Ref<Exec> x, base::Ref<CNode> n, base::Ref<Entity> e);

/** Living units whose body touches the circle, ordered by id. */
base::Array<base::Ref<Entity>> unitsInCircle(base::Ref<Rt> rt, double x, double y, double radius);

/** Context for the children of a delivery that hit `e`: the unit becomes the target, its place the place. */
base::Ref<FxCtx> hitCtx(base::Ref<FxCtx> c, base::Ref<Entity> e);

/**
 * Runs the children in `slot` once for every accepted unit in the list, in id order. This is one hit of an area:
 * every delivery that touches several units at once comes through here (circle, nova, cone, line area, the
 * pulse of a zone), so the Drone share of the wave rules applies to all of them alike.
 */
double runOnUnits(base::Ref<Rt> rt, base::Ref<Exec> x, base::Ref<CNode> n, std::string slot, base::Ref<FxCtx> c,
                  base::Array<base::Ref<Entity>> units);

/**
 * Evaluates an Amount now. Body-stat scaling reads strictly purchased base stats (invariant: Feedback) and is
 * capped relative to `a.flat` and the parameter's `max` (invariant: Scaling).
 */
double evalAmount(base::Ref<Rt> rt, base::Ref<Exec> x, base::Ref<FxCtx> c, base::Ref<Amount> a, double max = 5000);

/**
 * Queues damage on a unit. It is applied with all other damage of the tick. `direct` marks a hit that counts
 * for recharge sources and on-hit Daemons; ticks of damage over time are not direct.
 */
void dealDamage(base::Ref<Rt> rt, base::Ref<Exec> x, base::Ref<CNode> n, base::Ref<Entity> target, double amount, DamageType type, bool direct,
                bool fromEcho = false);

/** Unit vector from (ax, ay) to (bx, by); the fallback direction if the two points coincide. */
std::tuple<double, double> unitVector(double ax, double ay, double bx, double by, double fx, double fy);

}  // namespace cl::sim
