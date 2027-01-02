// A* on the nav layer of the grid, followed by string pulling. Integer costs keep the search exact.
#pragma once

#include <cstdint>
#include <vector>

#include "base/base.h"
#include "sim/world/grid.h"

namespace cl::sim {

/** What a search knows of a cell, together in memory: a step of the search reads one place per neighbour, not five. */
struct PathNode {
  std::int32_t f = 0;
  std::int32_t g = 0;
  std::int32_t parent = 0;
  /** Twice the search that reached it last, one more once that search closed it. */
  std::uint32_t stamp = 0;
};

/** Search buffers, reused between searches. A generation stamp makes each search independent of the last. */
struct PathScratch {
  std::vector<PathNode> nodes;
  double generation;
  /** Cells to look at next, a binary heap. Kept so that a search needs no new memory. */
  std::vector<std::int32_t> heap;
  base::Array<double> cells;
};
CL_FIELDS(PathScratch, nodes, generation, heap, cells);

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
