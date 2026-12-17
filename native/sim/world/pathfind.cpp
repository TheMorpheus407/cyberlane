// A* on the nav layer of the grid, followed by string pulling. Integer costs keep the search exact.
#include "sim/world/pathfind.h"

namespace cl::sim {

static bool before(base::Ref<PathScratch> s, double a, double b);
static void heapPush(base::Ref<PathScratch> s, double c);
static double heapPop(base::Ref<PathScratch> s);
static double octile(double cols, double a, double b);
static bool search(base::Ref<Grid> grid, base::Ref<PathScratch> s, double start, double goal, base::Uint8Array nav, base::Int32Array region);

constexpr double STRAIGHT = 10;
constexpr double DIAGONAL = 14;
/** How far (in cells) a start or goal outside the nav layer is snapped onto it. */
constexpr double START_SNAP_RINGS = 8;
constexpr double GOAL_SNAP_RINGS = 16;

base::Ref<PathScratch> createPathScratch(base::Ref<Grid> grid) {
  const double n = grid->cols * grid->rows;
  return base::make<PathScratch>({
      .g = base::Int32Array(n),
      .f = base::Int32Array(n),
      .parent = base::Int32Array(n),
      .seen = base::Uint32Array(n),
      .closed = base::Uint32Array(n),
      .generation = 0,
      .heap = base::Array<double>{},
      .cells = base::Array<double>{},
  });
}

/** Heap order: lower f first, then the deeper node, then the lower cell index. Total, hence deterministic. */
static bool before(base::Ref<PathScratch> s, double a, double b) {
  const double fa = s->f[a];
  const double fb = s->f[b];
  if (fa != fb) return fa < fb;
  const double ga = s->g[a];
  const double gb = s->g[b];
  if (ga != gb) return ga > gb;
  return a < b;
}

static void heapPush(base::Ref<PathScratch> s, double c) {
  const base::Array<double> h = s->heap;
  double i = h.length();
  h.push(c);
  while (i > 0) {
    const double p = base::shr(i - 1, 1);
    if (!before(s, c, h[p])) break;
    h.set(i, h[p]);
    i = p;
  }
  h.set(i, c);
}

static double heapPop(base::Ref<PathScratch> s) {
  const base::Array<double> h = s->heap;
  const double top = h[0];
  const double last = *h.pop();
  const double n = h.length();
  if (n > 0) {
    double i = 0;
    for (;;) {
      double child = 2 * i + 1;
      if (child >= n) break;
      if (child + 1 < n && before(s, h[child + 1], h[child])) child++;
      if (!before(s, h[child], last)) break;
      h.set(i, h[child]);
      i = child;
    }
    h.set(i, last);
  }
  return top;
}

static double octile(double cols, double a, double b) {
  const double ax = base::mod(a, cols);
  const double bx = base::mod(b, cols);
  const double dx = base::abs(ax - bx);
  const double dy = base::abs((a - ax) / cols - (b - bx) / cols);
  return STRAIGHT * (dx + dy) + (DIAGONAL - 2 * STRAIGHT) * base::min(dx, dy);
}

/** Cell path from start to goal (both nav cells) into s.cells, goal first. Returns false if unreachable. */
static bool search(base::Ref<Grid> grid, base::Ref<PathScratch> s, double start, double goal, base::Uint8Array nav, base::Int32Array region) {
  if (region[start] != region[goal]) return false;
  const double cols = grid->cols;
  s->generation++;
  const double gen = s->generation;
  s->heap.setLength(0);
  s->g.set(start, 0);
  s->f.set(start, octile(cols, start, goal));
  s->parent.set(start, -1);
  s->seen.set(start, gen);
  heapPush(s, start);
  while (s->heap.length() > 0) {
    const double cur = heapPop(s);
    if (s->closed[cur] == gen) continue;
    s->closed.set(cur, gen);
    if (cur == goal) {
      s->cells.setLength(0);
      for (double c = cur; c != -1; c = s->parent[c]) s->cells.push(c);
      return true;
    }
    const double gCur = s->g[cur];
    // Nav cells never touch the map border (erosion), so the eight neighbours always exist.
    for (double oy = -1; oy <= 1; oy++) {
      for (double ox = -1; ox <= 1; ox++) {
        if (ox == 0 && oy == 0) continue;
        const double nb = cur + oy * cols + ox;
        if (nav[nb] == 0 || s->closed[nb] == gen) continue;
        const bool diagonal = ox != 0 && oy != 0;
        if (diagonal && (nav[cur + ox] == 0 || nav[cur + oy * cols] == 0)) continue;
        const double g = gCur + (diagonal ? DIAGONAL : STRAIGHT);
        if (s->seen[nb] == gen && g >= s->g[nb]) continue;
        s->seen.set(nb, gen);
        s->g.set(nb, g);
        s->f.set(nb, g + octile(cols, nb, goal));
        s->parent.set(nb, cur);
        heapPush(s, nb);
      }
    }
  }
  return false;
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
