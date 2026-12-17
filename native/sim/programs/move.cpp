// Displacement: dashes, leaps, blinks, pushes and pulls. A displacement in progress replaces the unit's own
// walking (systems/movement.ts); it is a fixed number of ticks at a fixed step, so it is exact and replayable.
#include "sim/programs/move.h"

#include "sim/context.h"
#include "sim/programs/api.h"
#include "sim/programs/types.h"
#include "sim/systems/movement.h"
#include "sim/systems/vision.h"
#include "sim/types.h"
#include "sim/world/grid.h"

namespace cl::sim {

static void endOrders(base::Ref<Rt> rt, base::Ref<Entity> e, double towardId, bool own);

/** Maximum step in metres when searching along the line for a landing point. */
constexpr double LANDING_STEP = 0.25;

/**
 * An Operative that leaves its place other than on foot or by a push (dash, leap, blink, grapple, swap, return,
 * rewind, portal) is no longer attacking: its attack order and its attack-move end, so that it does not turn
 * round to its old target where it lands. After a gap closer of its own (`own`) it stands where
 * it lands: a walk order given before its latest cast ends too, so it does not walk back to a point clicked before;
 * what was ordered from that cast on stays, and it takes no target by itself for the guard's pause (content,
 * `operative.guard.pauseSeconds`). Moved by others, it keeps its walk order. `towardId` names the unit the movement
 * goes at: an attack order on that very unit stays, since closing in on the target is no escape.
 */
static void endOrders(base::Ref<Rt> rt, base::Ref<Entity> e, double towardId, bool own) {
  if (e->kind != EntityKind::operative || (own && e->orderSeq > e->castSeq)) return;
  if (e->order == ORDER_ATTACK && e->targetId != 0 && e->targetId == towardId) return;
  e->amActive = false;
  // Where it lands is the place it stands guard at (systems/orders.ts). After a gap closer of its own it takes no
  // target by itself for a while and forgets who damaged it before: it does not turn round where it lands.
  e->guardPlaced = false;
  if (own && rt->ctx->rules->guard->leash > 0) {
    e->guardTick = rt->world->tick + rt->ctx->rules->guard->pauseTicks;
    e->aggroId = 0;
  }
  if (e->order != ORDER_ATTACK && !own) return;
  e->order = ORDER_NONE;
  e->targetId = 0;
  e->allowOwn = false;
  e->keepAttacking = false;
  e->selfTarget = false;
  e->path = base::Array<double>{};
  e->pathIdx = 0;
}

/**
 * Starts moving `e` by `distance` metres along the unit vector (ux, uy) at `speed` metres per second.
 * A dash or a push is stopped by walls as any body is; a leap ignores them and must be given a legal landing.
 * `towardId` is the unit a dash or grapple closes in on; `own` is true for a movement of the unit's own Program
 * (see endOrders).
 */
void displace(base::Ref<Rt> rt, base::Ref<Entity> e, double ux, double uy, double distance, double speed, double kind, double towardId, bool own) {
  if (distance <= 0 || !controllable(e) || !e->alive) return;
  if (kind != DISP_PUSH) endOrders(rt, e, towardId, own);
  const double perTick = speed / rt->ctx->rules->tickRate;
  const double ticks = base::max(1, base::ceil(distance / perTick - 1e-9));
  const double step = distance / ticks;
  e->dispTicks = ticks;
  e->dispVX = ux * step;
  e->dispVY = uy * step;
  e->dispKind = kind;
}

/** A push or pull: the same movement, and the unit cannot act while it lasts. Enforces objective immunities and camp leash. */
void push(base::Ref<Rt> rt, base::Ref<Entity> e, double ux, double uy, double distance, double speed) {
  // Pit Boss Wrecker (campId < 0) and inert objectives are immune to all forced displacement.
  if (e->inert || isObjectiveBoss(e)) return;
  // A unit in the middle of a leap, in stasis, or CC-immune is not pushed around.
  if ((e->dispTicks > 0 && e->dispKind == DISP_LEAP) || base::bitAnd(e->prot, base::bitOr(PROT_STASIS, PROT_CC_IMMUNE)) != 0) return;
  double dist = distance;
  if (isMarchingWrecker(e)) dist = base::min(dist, 2);
  const double baseRadius = rt->ctx->rules->operative->radius;
  const double resist = e->kind == EntityKind::operative && e->radius > baseRadius ? baseRadius / e->radius : 1;
  dist *= resist;
  // Camp monsters cannot be displaced outside their camp leash circle.
  if (e->kind == EntityKind::neutral && e->campId >= 0) {
    const double leash = rt->ctx->rules->camps->leash;
    const double ox = e->x - e->homeX;
    const double oy = e->y - e->homeY;
    const double endX = ox + ux * dist;
    const double endY = oy + uy * dist;
    if (endX * endX + endY * endY > leash * leash) {
      // Solve |o + t*u|^2 = leash^2 for largest valid t in [0, dist].
      const double b = ox * ux + oy * uy;
      const double c = ox * ox + oy * oy - leash * leash;
      const double disc = b * b - c;
      if (disc <= 0) return;
      const double maxT = -b + base::sqrt(disc);
      dist = base::max(0, base::min(dist, maxT));
      if (dist <= 0.05) return;
    }
  }
  displace(rt, e, ux, uy, dist, speed, DISP_PUSH);
}

/**
 * If the aim is blocked, try the remaining range beyond it (blink and leap) before searching back toward the unit.
 */
std::tuple<double, double> landingPoint(base::Ref<Rt> rt, base::Ref<Entity> e, double tx, double ty, double remaining) {
  const base::Ref<Grid> g = rt->ctx->grid;
  const double dx = tx - e->x;
  const double dy = ty - e->y;
  const double d = base::sqrt(dx * dx + dy * dy);
  if (d < 1e-6) return {e->x, e->y};
  if (isNav(g, tx, ty, e->radius)) return {tx, ty};
  // Include the range limit even when the last step is shorter.
  for (double offset = 0; offset < remaining;) {
    offset = base::min(offset + LANDING_STEP, remaining);
    const double x = tx + (dx / d) * offset;
    const double y = ty + (dy / d) * offset;
    if (isNav(g, x, y, e->radius)) return {x, y};
  }
  const double steps = base::ceil(d / LANDING_STEP);
  for (double i = steps - 1; i > 0; i--) {
    const double f = i / steps;
    const double x = e->x + dx * f;
    const double y = e->y + dy * f;
    if (isNav(g, x, y, e->radius)) return {x, y};
  }
  return {e->x, e->y};
}

/**
 * Puts a unit somewhere at once, drops its route, and refreshes its visibility at the destination. `own` is true
 * for a movement of the unit's own Program: a walk ordered from its cast on goes on from the landing point.
 */
void relocate(base::Ref<Rt> rt, base::Ref<Entity> e, double x, double y, bool own) {
  endOrders(rt, e, 0, own);
  e->x = x;
  e->y = y;
  e->prevX = x;
  e->prevY = y;
  e->path = base::Array<double>{};
  e->pathIdx = 0;
  e->stuck = 0;
  e->dispTicks = 0;
  // Forces a fresh route to a chased target.
  e->chaseX = -1e9;
  e->chaseY = -1e9;
  if (own && e->order == ORDER_MOVE && !setGoal(rt->ctx, rt->world, e, e->goalX, e->goalY)) e->order = ORDER_NONE;
  refreshEntityVision(rt->ctx, rt->world, e);
}

}  // namespace cl::sim
