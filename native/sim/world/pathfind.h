// A* on the nav layer of the grid, followed by string pulling. Integer costs keep the search exact.
#pragma once

#include "base/base.h"
#include "sim/world/grid.h"

namespace cl::sim {

/** Search buffers, reused between searches. A generation stamp makes each search independent of the last. */
struct PathScratch {
  base::Int32Array g;
  base::Int32Array f;
  base::Int32Array parent;
  base::Uint32Array seen;
  base::Uint32Array closed;
  double generation;
  base::Array<double> heap;
  base::Array<double> cells;
};
CL_FIELDS(PathScratch, g, f, parent, seen, closed, generation, heap, cells);

base::Ref<PathScratch> createPathScratch(base::Ref<Grid> grid);

/**
 * Path from (sx, sy) to (gx, gy) as flat x, y pairs, without the start point. Start and goal are snapped onto the
 * nav layer if needed (the goal towards the start, so that a target inside a structure is approached from the
 * near side). Returns null if there is no route.
 */
base::Null<base::Array<double>> findPath(base::Ref<Grid> grid, base::Ref<PathScratch> s, double sx, double sy, double gx, double gy,
                                         double radius = 0.5);

/** Length of a flat path starting at (sx, sy). */
double pathLength(double sx, double sy, base::Array<double> path);

}  // namespace cl::sim
