// A* on the nav layer of the grid, followed by string pulling. Integer costs keep the search exact.
#include "sim/world/pathfind.h"

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <vector>

namespace cl::sim {

static bool search(base::Ref<Grid> grid, base::Ref<PathScratch> s, double start, double goal, base::Uint8Array nav, base::Int32Array region);

constexpr std::int32_t STRAIGHT = 10;
constexpr std::int32_t DIAGONAL = 14;
/** How far (in cells) a start or goal outside the nav layer is snapped onto it. */
constexpr double START_SNAP_RINGS = 8;
constexpr double GOAL_SNAP_RINGS = 16;

base::Ref<PathScratch> createPathScratch(base::Ref<Grid> grid) {
  const double n = grid->cols * grid->rows;
  return base::make<PathScratch>({
      .nodes = std::vector<PathNode>(static_cast<std::size_t>(n)),
      .generation = 0,
      .heap = {},
      .cells = base::Array<double>{},
  });
}

namespace {

/**
 * One search on whole numbers and unchecked arrays. Cells, costs and stamps fit into 32 bits on any map (a cost is at
 * most 14 per cell), so this is the arithmetic of doubles. The heap compares the costs a cell has now, not those it was
 * pushed with: which of two equally short routes is found depends on that, and with it every recorded match.
 */
class Search {
 public:
  Search(base::Ref<Grid> grid, base::Ref<PathScratch> s, base::Uint8Array nav, double target)
      : nodes(s->nodes.data()),
        nav(nav.data()),
        heap(s->heap),
        cols(static_cast<std::int32_t>(grid->cols)),
        rows(static_cast<std::int32_t>(grid->rows)),
        goal(static_cast<std::int32_t>(target)),
        goalX(goal % cols),
        goalY(goal / cols),
        gen(2 * static_cast<std::uint32_t>(++s->generation)) {
    heap.clear();
  }

  /** Whether there is a way from `start` to the goal; `parent` then leads back along it. */
  bool run(std::int32_t start) {
    reach(start, start % cols, start / cols, 0, -1);
    while (!heap.empty()) {
      const std::int32_t cur = pop();
      if (nodes[cur].stamp == gen + 1) continue;
      nodes[cur].stamp = gen + 1;
      if (cur == goal) return true;
      expand(cur);
    }
    return false;
  }

 private:
  void expand(std::int32_t cur) {
    const std::int32_t x = cur % cols;
    const std::int32_t y = cur / cols;
    const std::int32_t costHere = nodes[cur].g;
    // Nav cells never touch the map border (erosion), so the eight neighbours always exist; nothing below checks it.
    if (x < 1 || y < 1 || x >= cols - 1 || y >= rows - 1) throw base::Error("path search: a nav cell on the border of the map");
    for (std::int32_t oy = -1; oy <= 1; oy++) {
      for (std::int32_t ox = -1; ox <= 1; ox++) {
        if (ox == 0 && oy == 0) continue;
        const std::int32_t nb = cur + oy * cols + ox;
        if (nav[nb] == 0) continue;
        const PathNode& next = nodes[nb];
        if (next.stamp == gen + 1) continue;
        const bool diagonal = ox != 0 && oy != 0;
        if (diagonal && (nav[cur + ox] == 0 || nav[cur + oy * cols] == 0)) continue;
        const std::int32_t cost = costHere + (diagonal ? DIAGONAL : STRAIGHT);
        if (next.stamp == gen && cost >= next.g) continue;
        reach(nb, x + ox, y + oy, cost, cur);
      }
    }
  }

  void reach(std::int32_t c, std::int32_t x, std::int32_t y, std::int32_t cost, std::int32_t from) {
    nodes[c] = {.f = cost + octile(x, y), .g = cost, .parent = from, .stamp = gen};
    push(c);
  }

  [[nodiscard]] std::int32_t octile(std::int32_t x, std::int32_t y) const {
    const std::int32_t dx = std::abs(x - goalX);
    const std::int32_t dy = std::abs(y - goalY);
    return STRAIGHT * (dx + dy) + (DIAGONAL - 2 * STRAIGHT) * std::min(dx, dy);
  }

  /** Heap order: lower f first, then the deeper node, then the lower cell index. Total, hence deterministic. */
  [[nodiscard]] bool before(std::int32_t a, std::int32_t b) const {
    const PathNode& na = nodes[a];
    const PathNode& nb = nodes[b];
    if (na.f != nb.f) return na.f < nb.f;
    if (na.g != nb.g) return na.g > nb.g;
    return a < b;
  }

  void push(std::int32_t c) {
    std::size_t i = heap.size();
    heap.push_back(c);
    while (i > 0) {
      const std::size_t p = (i - 1) / 2;
      if (!before(c, heap[p])) break;
      heap[i] = heap[p];
      i = p;
    }
    heap[i] = c;
  }

  std::int32_t pop() {
    const std::int32_t top = heap.front();
    const std::int32_t last = heap.back();
    heap.pop_back();
    const std::size_t n = heap.size();
    if (n == 0) return top;
    std::size_t i = 0;
    for (;;) {
      std::size_t child = 2 * i + 1;
      if (child >= n) break;
      if (child + 1 < n && before(heap[child + 1], heap[child])) child++;
      if (!before(heap[child], last)) break;
      heap[i] = heap[child];
      i = child;
    }
    heap[i] = last;
    return top;
  }

  PathNode* nodes;
  const std::uint8_t* nav;
  std::vector<std::int32_t>& heap;
  std::int32_t cols;
  std::int32_t rows;
  std::int32_t goal;
  std::int32_t goalX;
  std::int32_t goalY;
  std::uint32_t gen;
};

}  // namespace

/** Cell path from start to goal (both nav cells) into s.cells, goal first. Returns false if unreachable. */
static bool search(base::Ref<Grid> grid, base::Ref<PathScratch> s, double start, double goal, base::Uint8Array nav, base::Int32Array region) {
  if (region[start] != region[goal]) return false;
  if (static_cast<double>(s->nodes.size()) != nav.length()) throw base::Error("path search: the buffers belong to another grid");
  if (!Search(grid, s, nav, goal).run(static_cast<std::int32_t>(start))) return false;
  s->cells.setLength(0);
  for (auto c = static_cast<std::int32_t>(goal); c != -1; c = s->nodes[static_cast<std::size_t>(c)].parent) s->cells.push(c);
  return true;
}

/**
 * Path from (sx, sy) to (gx, gy) as flat x, y pairs, without the start point. Start and goal are snapped onto the
 * nav layer if needed (the goal towards the start, so that a target inside a structure is approached from the
 * near side). Returns null if there is no route.
 */
base::Null<base::Array<double>> findPath(base::Ref<Grid> grid, base::Ref<PathScratch> s, double sx, double sy, double gx, double gy, double radius) {
  const double cell = grid->cell;
  const double cols = grid->cols;
  const auto navMaskForResult = navMaskFor(grid, radius);
  const base::Uint8Array nav = navMaskForResult->nav;
  const base::Int32Array region = navMaskForResult->region;
  const double start = nearestNavCell(grid, sx, sy, gx, gy, START_SNAP_RINGS, nav);
  const double goal = nearestNavCell(grid, gx, gy, sx, sy, GOAL_SNAP_RINGS, nav);
  if (start == -1 || goal == -1) return base::none;
  const bool startExact = base::floor(sx / cell) + base::floor(sy / cell) * cols == start;
  const bool goalExact = base::floor(gx / cell) + base::floor(gy / cell) * cols == goal;
  const double goalCx = base::mod(goal, cols);
  const double endX = goalExact ? gx : (goalCx + 0.5) * cell;
  const double endY = goalExact ? gy : ((goal - goalCx) / cols + 0.5) * cell;
  if (startExact && lineClear(grid, nav, sx, sy, endX, endY)) return base::Array<double>{endX, endY};
  if (!search(grid, s, start, goal, nav, region)) return base::none;

  // s.cells holds the route goal first. Walk it start to goal and keep only the corners that are needed.
  const base::Array<double> cells = s->cells;
  const base::Array<double> out;
  double ax = sx;
  double ay = sy;
  double i = cells.length() - 1;
  if (!startExact) {
    const double c = cells[i];
    const double cx = base::mod(c, cols);
    ax = (cx + 0.5) * cell;
    ay = ((c - cx) / cols + 0.5) * cell;
    out.push(ax, ay);
  }
  while (i > 0) {
    // Furthest cell that can be reached from the anchor in a straight nav line.
    double k = i - 1;
    while (k > 0) {
      const double c = cells[k - 1];
      const double cx = base::mod(c, cols);
      if (!lineClear(grid, nav, ax, ay, (cx + 0.5) * cell, ((c - cx) / cols + 0.5) * cell)) break;
      k--;
    }
    const double c = cells[k];
    const double cx = base::mod(c, cols);
    ax = (cx + 0.5) * cell;
    ay = ((c - cx) / cols + 0.5) * cell;
    out.push(ax, ay);
    i = k;
  }
  if (out.length() >= 2) {
    out.set(out.length() - 2, endX);
    out.set(out.length() - 1, endY);
  } else {
    out.push(endX, endY);
  }
  return out;
}

/** Length of a flat path starting at (sx, sy). */
double pathLength(double sx, double sy, base::Array<double> path) {
  double len = 0;
  double px = sx;
  double py = sy;
  for (double i = 0; i < path.length(); i += 2) {
    const double dx = path[i] - px;
    const double dy = path[i + 1] - py;
    len += base::sqrt(dx * dx + dy * dy);
    px = path[i];
    py = path[i + 1];
  }
  return len;
}

}  // namespace cl::sim
