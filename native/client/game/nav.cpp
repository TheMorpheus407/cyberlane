// Client-side navigation for predicting the own Operative. It uses the core's own grid and path search (pure
// functions of the map), so the predicted route is the route the server will plan. The two adjustments the
// server makes on top (mirrored search for team B, bending the last leg for a nearby new goal) are copied from
// packages/sim/src/systems/movement.ts and must follow it.
#include "client/game/nav.h"

#include "base/inexact.h"
#include "sim/content/data.h"
#include "sim/world/grid.h"
#include "sim/world/pathfind.h"

namespace cl::client {

constexpr double RETARGET_RADIUS = 3;
/** A snapped order that ends this close to the Operative (metres) goes nowhere. */
constexpr double NOWHERE_RADIUS = 1;

base::Ref<MoveEnd> moveEnd(double fromX, double fromY, double x, double y, base::Array<double> route) {
  const double n = route.length();
  if (n < 2) return base::make<MoveEnd>({.x = x, .y = y, .refused = false});
  const double endX = route[n - 2];
  const double endY = route[n - 1];
  const bool snapped = endX != x || endY != y;
  if (snapped && base::inexact::hypot(endX - fromX, endY - fromY) <= NOWHERE_RADIUS) return base::make<MoveEnd>({.x = x, .y = y, .refused = true});
  return base::make<MoveEnd>({.x = endX, .y = endY, .refused = false});
}

Nav::Nav(base::Ref<sim::MapData> map, base::Ref<sim::BalanceData> balance, sim::TeamName team)
    : grid([&] {
        const auto footprints = map->structures.map([&](base::Ref<sim::MapStructure> s) {
          return base::make<sim::Footprint>(
              {.x = s->x, .y = s->y, .r = base::field<base::Ref<sim::StructureData>>(balance->structures, base::str(s->kind))->radius});
        });
        return sim::buildGrid(map, footprints);
      }()),
      scratch(sim::createPathScratch(grid)),
      mirrored(team == sim::TeamName::B) {}

bool Nav::isOpen(double x, double y) {
  const double c = sim::cellAt(grid, x, y);
  return c >= 0 && grid->open[c] == 1;
}

double Nav::cover(double x, double y) {
  return sim::coverAt(grid, x, y);
}

bool Nav::lineOfSight(double ax, double ay, double bx, double by) {
  return sim::lineClear(grid, grid->open, ax, ay, bx, by);
}

/** The route the server plans from (sx, sy) to the goal, as flat x, y pairs; null if it would refuse. */
base::Null<base::Array<double>> Nav::path(double sx, double sy, double gx, double gy, double radius) {
  const auto g = grid;
  const double x = base::max(0, base::min(g->width - 0.001, gx));
  const double y = base::max(0, base::min(g->height - 0.001, gy));
  const auto mirroredResult = mirrored ? mirroredPath(sx, sy, x, y, radius) : base::none;
  return mirroredResult.has() ? mirroredResult : sim::findPath(g, scratch, sx, sy, x, y, radius);
}

/**
 * Like the server's retarget: a goal within 3 m of the current route's end keeps the route and bends its last
 * leg, if that leg is walkable. Returns the new route or null.
 */
base::Null<base::Array<double>> Nav::retarget(base::Array<double> path, double idx, double px, double py, double gx, double gy, double radius) {
  const double n = path.length();
  if (idx >= n || n < 2) return base::none;
  const double dx = gx - path[n - 2];
  const double dy = gy - path[n - 1];
  if (dx * dx + dy * dy > RETARGET_RADIUS * RETARGET_RADIUS) return base::none;
  const bool fromLast = idx <= n - 4;
  const double ax = fromLast ? path[n - 4] : px;
  const double ay = fromLast ? path[n - 3] : py;
  if (!sim::lineClear(grid, sim::navMaskFor(grid, radius)->nav, ax, ay, gx, gy)) return base::none;
  const auto out = path.slice();
  out.set(n - 2, gx);
  out.set(n - 1, gy);
  return out;
}

/**
 * A point the server will route to, near (x, y): the point itself if a route exists, else the centre of the
 * nearest routable cell. A click on a wall then walks to the wall's edge instead of doing nothing.
 */
base::Null<base::Ref<ReachableResult>> Nav::reachable(double fromX, double fromY, double x, double y, double radius) {
  if (path(fromX, fromY, x, y, radius)) return base::make<ReachableResult>({.x = x, .y = y});
  const double c = sim::nearestNavCell(grid, x, y, fromX, fromY, 120, sim::navMaskFor(grid, radius)->nav);
  if (c == -1) return base::none;
  const double cx = base::mod(c, grid->cols);
  const auto p = base::make<ReachableResult>({.x = (cx + 0.5) * grid->cell, .y = ((c - cx) / grid->cols + 0.5) * grid->cell});
  return path(fromX, fromY, p->x, p->y, radius) ? base::Null<base::Ref<ReachableResult>>(p) : base::none;
}

base::Null<base::Array<double>> Nav::mirroredPath(double sx, double sy, double gx, double gy, double radius) {
  const auto g = grid;
  const auto path = sim::findPath(g, scratch, g->width - sx, sy, g->width - gx, gy, radius);
  if (!path) return base::none;
  const auto mask = radius <= 0.55 ? g->free : sim::navMaskFor(g, radius)->nav;
  double px = sx;
  double py = sy;
  for (double i = 0; i < (*path).length(); i += 2) {
    (*path).set(i, g->width - (*path)[i]);
    if (!sim::lineClear(g, mask, px, py, (*path)[i], (*path)[i + 1])) return base::none;
    px = (*path)[i];
    py = (*path)[i + 1];
  }
  return path;
}

}  // namespace cl::client
