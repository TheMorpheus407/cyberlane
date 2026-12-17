#pragma once

#include "base/base.h"
#include "client/world/placements.h"

namespace cl::client {

/** A footprint on the map: centre, size along its own axes, heading. */
struct Footprint {
  double x;
  double y;
  double width;
  double depth;
  double yaw;
};
CL_FIELDS(Footprint, x, y, width, depth, yaw);

/** How deep two rotated footprints reach into each other: the smallest overlap over their four axes, 0 when apart. */
double penetration(base::Ref<Footprint> a, base::Ref<Footprint> b);

/**
 * No free-standing street piece stands in a house front, a tower, a lantern, a bench or another piece. A piece that
 * does steps aside by the shortest way (up to 3.2 m, sixteen directions) to ground it may stand on, or is left out:
 * a lamp inside a shop window is worse than one lamp fewer. Everything else keeps its place and order.
 */
base::Array<base::Ref<WorldPlacement>> clearStreetPieces(base::Array<base::Ref<WorldPlacement>> pieces, base::Record<base::Ref<KitDims>> kit,
                                                         base::Array<base::Ref<Footprint>> bodies,
                                                         base::Fn<bool(base::Ref<WorldPlacement> p, bool moved)> mayStand);

}  // namespace cl::client
