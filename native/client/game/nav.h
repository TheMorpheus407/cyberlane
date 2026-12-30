// Client-side navigation for predicting the own Operative. It uses the core's own grid and path search (pure
// functions of the map), so the predicted route is the route the server will plan. The two adjustments the
// server makes on top (mirrored search for team B, bending the last leg for a nearby new goal) are copied from
// packages/sim/src/systems/movement.ts and must follow it.
#pragma once

#include "base/base.h"
#include "sim/content/data.h"
#include "sim/world/grid.h"
#include "sim/world/pathfind.h"

namespace cl::client {

struct ReachableResult {
  double x;
  double y;
};
CL_FIELDS(ReachableResult, x, y);

/** Where a move order ends, for its marker. */
struct MoveEnd {
  double x;
  double y;
  /** The click was snapped to where the Operative already stands: the order leads nowhere. */
  bool refused;
};
CL_FIELDS(MoveEnd, x, y, refused);

/**
 * The marker of an order from (fromX, fromY) to a click at (x, y) that walks `route` (flat x, y pairs): the route's
 * last point, or the click itself, refused, if snapping it to walkable ground left the Operative where it is.
 */
base::Ref<MoveEnd> moveEnd(double fromX, double fromY, double x, double y, base::Array<double> route);

class Nav {
 public:
  const base::Ref<sim::Grid> grid;

 private:
  const base::Ref<sim::PathScratch> scratch;
  const bool mirrored;

 public:
  Nav(base::Ref<sim::MapData> map, base::Ref<sim::BalanceData> balance, sim::TeamName team);

  bool isOpen(double x, double y);

  double cover(double x, double y);

  bool lineOfSight(double ax, double ay, double bx, double by);

  /** The route the server plans from (sx, sy) to the goal, as flat x, y pairs; null if it would refuse. */
  base::Null<base::Array<double>> path(double sx, double sy, double gx, double gy, double radius = 0.5);

  /**
   * Like the server's retarget: a goal within 3 m of the current route's end keeps the route and bends its last
   * leg, if that leg is walkable. Returns the new route or null.
   */
  base::Null<base::Array<double>> retarget(base::Array<double> path, double idx, double px, double py, double gx, double gy, double radius = 0.5);

  /**
   * A point the server will route to, near (x, y): the point itself if a route exists, else the centre of the
   * nearest routable cell. A click on a wall then walks to the wall's edge instead of doing nothing.
   */
  base::Null<base::Ref<ReachableResult>> reachable(double fromX, double fromY, double x, double y, double radius = 0.5);

 private:
  base::Null<base::Array<double>> mirroredPath(double sx, double sy, double gx, double gy, double radius);
};

}  // namespace cl::client
