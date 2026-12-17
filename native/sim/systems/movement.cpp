// Movement: path following, separation of bodies, circle collision against walls, and a stuck guard.
#include "sim/systems/movement.h"
#include "sim/programs/interception.h"
#include "sim/programs/statusHooks.h"
#include "sim/systems/targeting.h"
#include "sim/world/entity.h"
#include "sim/world/pathfind.h"
#include "sim/world/spatial.h"

namespace cl::sim {

static base::Null<base::Array<double>> mirroredPath(base::Ref<Grid> g, base::Ref<World> world, double sx, double sy, double gx, double gy,
                                                    double radius);
static bool retarget(base::Ref<Grid> g, base::Ref<Entity> e, double gx, double gy);
static bool held(base::Ref<Entity> e, double tick);
static void forcedStep(base::Ref<MatchContext> ctx, base::Ref<World> world, base::Ref<Entity> e);
static bool flying(base::Ref<Entity> e);
static void displaceStep(base::Ref<MatchContext> ctx, base::Ref<World> world, base::Ref<Entity> e);
static void followPath(base::Ref<Entity> e);
static bool isBody(base::Ref<Entity> e);
static void separate(base::Ref<MatchContext> ctx, base::Ref<World> world);

/** Share of an overlap that is resolved per tick. Below 1 keeps crowds from jittering. */
constexpr double SEPARATION_STIFFNESS = 0.8;
/** Largest body radius, for neighbour queries. */
constexpr double MAX_RADIUS = 2;
/** Ticks without progress after which a unit plans its route again. */
constexpr double STUCK_TICKS = 15;
/** A new goal this close to the old one reuses the current route. */
constexpr double RETARGET_RADIUS = 3;

/** Plans a route to the point (A* with a straight-line shortcut). Returns false if there is none. */
bool setGoal(base::Ref<MatchContext> ctx, base::Ref<World> world, base::Ref<Entity> e, double x, double y) {
  const auto g = ctx->grid;
  const double gx = base::max(0.5, base::min(g->width - 0.5, x));
  const double gy = base::max(0.5, base::min(g->height - 0.5, y));
  if (e->terrainPass) {
    steerTo(e, gx, gy);
    e->stuck = 0;
    return true;
  }
  if (retarget(g, e, gx, gy)) return true;
  const base::Null<base::Array<double>> mirrored = e->team == 1 ? mirroredPath(g, world, e->x, e->y, gx, gy, e->radius) : base::none;
  const auto path = mirrored.has() ? mirrored : findPath(g, world->pathScratch, e->x, e->y, gx, gy, e->radius);
  if (!path) return false;
  e->path = *path;
  e->pathIdx = 0;
  e->goalX = (*path)[path->length() - 2];
  e->goalY = (*path)[path->length() - 1];
  e->stuck = 0;
  return true;
}

/**
 * Route for a unit of team B, searched in the mirror image of the map and mirrored back. The search breaks ties
 * between equally short routes by cell index, which is not left-right symmetric; searching for team B in the
 * mirrored map gives both teams routes of exactly the same shape in mirrored situations. Returns null if the map
 * is not symmetric along the route, in which case the caller searches directly.
 */
static base::Null<base::Array<double>> mirroredPath(base::Ref<Grid> g, base::Ref<World> world, double sx, double sy, double gx, double gy,
                                                    double radius) {
  const auto path = findPath(g, world->pathScratch, g->width - sx, sy, g->width - gx, gy, radius);
  if (!path) return base::none;
  const auto mask = radius <= 0.55 ? g->free : navMaskFor(g, radius)->nav;
  double px = sx;
  double py = sy;
  for (double i = 0; i < path->length(); i += 2) {
    (*path).set(i, g->width - (*path)[i]);
    if (!lineClear(g, mask, px, py, (*path)[i], (*path)[i + 1])) return base::none;
    px = (*path)[i];
    py = (*path)[i + 1];
  }
  return path;
}

/**
 * A goal that has shifted only a little while the unit is still on its way keeps the route: the last leg is bent
 * to the new goal if that leg is walkable. Saves a search for every small correction of a far goal.
 */
static bool retarget(base::Ref<Grid> g, base::Ref<Entity> e, double gx, double gy) {
  const double n = e->path.length();
  if (e->pathIdx >= n || n < 2) return false;
  const double dx = gx - e->path[n - 2];
  const double dy = gy - e->path[n - 1];
  if (dx * dx + dy * dy > RETARGET_RADIUS * RETARGET_RADIUS) return false;
  const bool fromLast = e->pathIdx <= n - 4;
  const double px = fromLast ? e->path[n - 4] : e->x;
  const double py = fromLast ? e->path[n - 3] : e->y;
  if (!lineClear(g, navMaskFor(g, e->radius)->nav, px, py, gx, gy)) return false;
  e->path.set(n - 2, gx);
  e->path.set(n - 1, gy);
  e->goalX = gx;
  e->goalY = gy;
  return true;
}

/** Walks straight at a nearby point without planning; walls are handled by collision and the stuck guard. */
void steerTo(base::Ref<Entity> e, double x, double y) {
  if (e->path.length() == 2) {
    e->path.set(0, x);
    e->path.set(1, y);
  } else {
    e->path = base::Array<double>{x, y};
  }
  e->pathIdx = 0;
  e->goalX = x;
  e->goalY = y;
}

void stopMoving(base::Ref<Entity> e) {
  if (e->path.length() != 0) e->path = base::Array<double>{};
  e->pathIdx = 0;
  e->stuck = 0;
}

bool isMoving(base::Ref<Entity> e) {
  return e->pathIdx < e->path.length();
}

/** True while a unit may not walk: rooted, stunned, knocked up, sleeping, suppressed, in stasis, or busy. */
static bool held(base::Ref<Entity> e, double tick) {
  return base::bitAnd(e->cc, base::bitOr(CC_HARD, CC_ROOT)) != 0 || base::bitAnd(e->prot, PROT_STASIS) != 0 || tick < e->busyUntil;
}

/** Forced walk under taunt (toward taunter until in attack range), forced_attack, charm (toward source), or fear (away from source). */
static void forcedStep(base::Ref<MatchContext> ctx, base::Ref<World> world, base::Ref<Entity> e) {
  const auto fc = forcedControl(base::make<ForcedControlWorld>({.statuses = world->statuses}), e);
  if (!fc) return;
  const auto src = getEntity(world, fc->sourceId);
  if (!src || !src->alive || src->removed) return;
  if (fc->kind == ForcedControlResultKind::taunt || fc->kind == ForcedControlResultKind::forced_attack) {
    if (!isAttackable(*src) || inAttackRange(e, *src)) return;
  }
  const double dx = fc->kind == ForcedControlResultKind::fear ? e->x - src->x : src->x - e->x;
  const double dy = fc->kind == ForcedControlResultKind::fear ? e->y - src->y : src->y - e->y;
  const double d = base::sqrt(dx * dx + dy * dy);
  if (d < 1e-6) return;
  const double step = fc->kind == ForcedControlResultKind::fear ? e->speed : base::min(e->speed, base::max(0, d - (e->radius + src->radius)));
  if (step <= 0) return;
  const double ux = dx / d;
  const double uy = dy / d;
  double nx = e->x + ux * step;
  double ny = e->y + uy * step;
  // Camp monsters under charm/fear/taunt stay bounded within their camp leash.
  if (e->kind == EntityKind::neutral && e->campId >= 0) {
    const double leash = ctx->rules->camps->leash;
    const double ldx = nx - e->homeX;
    const double ldy = ny - e->homeY;
    const double ld2 = ldx * ldx + ldy * ldy;
    if (ld2 > leash * leash) {
      const double ld = base::sqrt(ld2);
      nx = e->homeX + (ldx / ld) * leash;
      ny = e->homeY + (ldy / ld) * leash;
    }
  }
  const double movedX = nx - e->x;
  const double movedY = ny - e->y;
  e->x = nx;
  e->y = ny;
  e->facingX = ux;
  e->facingY = uy;
  e->walked = base::sqrt(movedX * movedX + movedY * movedY);
}

/** True while a unit is in the air (a leap): it passes walls and bodies. */
static bool flying(base::Ref<Entity> e) {
  return e->dispTicks > 0 && e->dispKind == DISP_LEAP;
}

/**
 * One tick of a dash, leap, push or pull. When it ends, an Operative that was on its way plans its route again
 * from where it now stands.
 */
static void displaceStep(base::Ref<MatchContext> ctx, base::Ref<World> world, base::Ref<Entity> e) {
  e->x += e->dispVX;
  e->y += e->dispVY;
  e->dispTicks--;
  if (e->dispTicks > 0) return;
  e->dispKind = DISP_NONE;
  if (e->kind == EntityKind::operative) {
    // A chased target gets a fresh route; a move order keeps its goal.
    e->chaseX = -1e9;
    e->chaseY = -1e9;
    if (e->pathIdx < e->path.length() && !setGoal(ctx, world, e, e->goalX, e->goalY)) stopMoving(e);
  }
}

static void followPath(base::Ref<Entity> e) {
  double budget = e->speed;
  const double start = budget;
  while (budget > 0 && e->pathIdx < e->path.length()) {
    const double dx = e->path[e->pathIdx] - e->x;
    const double dy = e->path[e->pathIdx + 1] - e->y;
    const double d = base::sqrt(dx * dx + dy * dy);
    if (d <= budget) {
      if (d > 1e-6) {
        e->facingX = dx / d;
        e->facingY = dy / d;
      }
      e->x = e->path[e->pathIdx];
      e->y = e->path[e->pathIdx + 1];
      e->pathIdx += 2;
      budget -= d;
    } else {
      const double ux = dx / d;
      const double uy = dy / d;
      e->facingX = ux;
      e->facingY = uy;
      e->x += ux * budget;
      e->y += uy * budget;
      budget = 0;
    }
  }
  e->walked = start - budget;
}

/** Pushes a circle out of blocked cells. */
void resolveWalls(base::Ref<Grid> grid, base::Ref<Entity> e) {
  const double cell = grid->cell;
  const double r = e->radius;
  for (double iter = 0; iter < 3; iter++) {
    bool touched = false;
    const double cx0 = base::floor((e->x - r) / cell);
    const double cx1 = base::floor((e->x + r) / cell);
    const double cy0 = base::floor((e->y - r) / cell);
    const double cy1 = base::floor((e->y + r) / cell);
    for (double cy = cy0; cy <= cy1; cy++) {
      for (double cx = cx0; cx <= cx1; cx++) {
        const bool outside = cx < 0 || cy < 0 || cx >= grid->cols || cy >= grid->rows;
        if (!outside && grid->free[cy * grid->cols + cx] == 1) continue;
        const double nx = base::max(cx * cell, base::min((cx + 1) * cell, e->x));
        const double ny = base::max(cy * cell, base::min((cy + 1) * cell, e->y));
        const double dx = e->x - nx;
        const double dy = e->y - ny;
        const double d2 = dx * dx + dy * dy;
        if (d2 >= r * r) continue;
        if (d2 < 1e-12) {
          // The centre itself is inside a wall: put the unit back onto the nearest routable cell.
          const double c = nearestNavCell(grid, e->x, e->y, e->x, e->y, 12, navMaskFor(grid, r)->nav);
          if (c != -1) {
            const double ccx = base::mod(c, grid->cols);
            e->x = (ccx + 0.5) * cell;
            e->y = ((c - ccx) / grid->cols + 0.5) * cell;
          }
          return;
        }
        const double d = base::sqrt(d2);
        e->x += (dx / d) * (r - d);
        e->y += (dy / d) * (r - d);
        touched = true;
      }
    }
    if (!touched) return;
  }
}

static bool isBody(base::Ref<Entity> e) {
  return e->alive && !e->removed && (e->kind == EntityKind::operative || e->kind == EntityKind::drone || e->kind == EntityKind::neutral) &&
         !flying(e) && !e->terrainPass;
}

/** Computes all pushes from the positions after the move, then applies them, so the result has no unit order. */
static void separate(base::Ref<MatchContext> ctx, base::Ref<World> world) {
  const double baseR = ctx->balance->operative->radius;
  const auto index = world->spatial;
  const auto list = world->entities;
  for (double i = 0; i < list.length(); i++) {
    const auto a = list[i];
    // Stealthed bodies do not push or deflect visible units (prevents body-blocking fog leaks).
    if (!isBody(a) || a->stealth > 0) continue;
    const double reach = a->radius + MAX_RADIUS;
    const double c0 = bucketCol(index, a->x - reach);
    const double c1 = bucketCol(index, a->x + reach);
    const double r0 = bucketRow(index, a->y - reach);
    const double r1 = bucketRow(index, a->y + reach);
    for (double r = r0; r <= r1; r++) {
      for (double c = c0; c <= c1; c++) {
        const auto bucket = index->buckets[r * index->cols + c];
        const double count = index->counts[r * index->cols + c];
        for (double k = 0; k < count; k++) {
          const auto b = bucket[k];
          if (b->id <= a->id || !isBody(b) || b->stealth > 0) continue;
          double dx = b->x - a->x;
          double dy = b->y - a->y;
          const double min = a->radius + b->radius;
          const double d2 = dx * dx + dy * dy;
          if (d2 >= min * min) continue;
          double d = base::sqrt(d2);
          if (d < 1e-6) {
            // Allies that converged on a waypoint can keep the sides they arrived from. If they
            // started together, make room across their facing instead of pushing down the same path.
            const bool allies = a->team == b->team && a->kind == EntityKind::operative && b->kind == EntityKind::operative;
            dx = allies ? b->prevX - a->prevX : 0;
            dy = allies ? b->prevY - a->prevY : 0;
            d = base::sqrt(dx * dx + dy * dy);
            if (d < 1e-6) {
              dx = allies ? -a->facingY : 1;
              dy = allies ? a->facingX : 0;
              d = 1;
            }
          }
          const double overlap = (min - (d2 < 1e-12 ? 0 : d)) * SEPARATION_STIFFNESS;
          const bool aFixed = a->speed == 0;
          const bool bFixed = b->speed == 0;
          if (aFixed && bFixed) continue;
          const double rA = a->kind == EntityKind::operative ? a->radius / baseR : 1;
          const double rB = b->kind == EntityKind::operative ? b->radius / baseR : 1;
          const double massA = rA * rA;
          const double massB = rB * rB;
          const double shareA = aFixed ? 0 : bFixed ? 1 : massB / (massA + massB);
          const double ux = dx / d;
          const double uy = dy / d;
          a->pushX -= ux * overlap * shareA;
          a->pushY -= uy * overlap * shareA;
          b->pushX += ux * overlap * (1 - shareA);
          b->pushY += uy * overlap * (1 - shareA);
        }
      }
    }
  }
}

void moveUnits(base::Ref<MatchContext> ctx, base::Ref<World> world) {
  const auto list = world->entities;
  const double tick = world->tick;
  for (double i = 0; i < list.length(); i++) {
    const auto e = list[i];
    if (e->walked != 0) e->walked = 0;
    if (e->dispTicks > 0) {
      // A displacement replaces the unit's own walking for as long as it lasts.
      if (e->alive && !e->removed)
        displaceStep(ctx, world, e);
      else
        e->dispTicks = 0;
      continue;
    }
    if (e->speed > 0 &&
        (isBody(e) || (e->alive && !e->removed && e->terrainPass &&
                       (e->kind == EntityKind::operative || e->kind == EntityKind::drone || e->kind == EntityKind::neutral) && !flying(e))) &&
        !held(e, tick)) {
      if (base::bitAnd(e->cc, CC_FORCED) != 0)
        forcedStep(ctx, world, e);
      else if (e->pathIdx < e->path.length())
        followPath(e);
    }
  }
  rebuildSpatialIndex(world->spatial, list);
  separate(ctx, world);
  const auto tempWalls = world->tempWalls;
  for (double i = 0; i < list.length(); i++) {
    const auto e = list[i];
    if (!e->alive || e->removed || (e->kind != EntityKind::operative && e->kind != EntityKind::drone && e->kind != EntityKind::neutral)) continue;
    if (flying(e)) {
      // In the air: no pushes, no walls. The landing point was checked when the leap began.
      e->prevX = e->x;
      e->prevY = e->y;
      e->stillSince = tick + 1;
      continue;
    }
    if (e->speed == 0) continue;
    if (e->pushX != 0 || e->pushY != 0) {
      e->x += e->pushX;
      e->y += e->pushY;
      e->pushX = 0;
      e->pushY = 0;
    }
    if (e->terrainPass) {
      e->x = base::max(0.5, base::min(ctx->grid->width - 0.5, e->x));
      e->y = base::max(0.5, base::min(ctx->grid->height - 0.5, e->y));
    } else {
      resolveWalls(ctx->grid, e);
      // Push bodies out of temporary Program-created walls (wld.wall, wld.enclosure).
      for (double w = 0; w < tempWalls.length(); w++) {
        const auto wall = tempWalls[w];
        if (wall->removed || !wall->alive || !stopsBody(wall, e->team)) continue;
        double dx = e->x - wall->x;
        double dy = e->y - wall->y;
        const double min = e->radius + wall->radius;
        const double d2 = dx * dx + dy * dy;
        if (d2 >= min * min) continue;
        double d = base::sqrt(d2);
        if (d < 1e-6) {
          dx = 1;
          dy = 0;
          d = 1;
        }
        e->x += (dx / d) * (min - d);
        e->y += (dy / d) * (min - d);
      }
      if (tempWalls.length() > 0) resolveWalls(ctx->grid, e);
    }
    if (e->x != e->prevX || e->y != e->prevY) e->stillSince = tick + 1;
    if (e->pathIdx < e->path.length() && e->dispTicks == 0 && !held(e, tick)) {
      const double mx = e->x - e->prevX;
      const double my = e->y - e->prevY;
      const double need = e->speed * 0.2;
      if (mx * mx + my * my < need * need) {
        e->stuck++;
        if (e->stuck >= STUCK_TICKS) {
          // A new plan from where the unit stands. The old route is dropped first: with it in place, setGoal
          // would find the goal unchanged and keep the very route the unit is stuck on.
          const double gx = e->goalX;
          const double gy = e->goalY;
          stopMoving(e);
          setGoal(ctx, world, e, gx, gy);
        }
      } else {
        e->stuck = 0;
      }
    }
    e->prevX = e->x;
    e->prevY = e->y;
  }
}

}  // namespace cl::sim
