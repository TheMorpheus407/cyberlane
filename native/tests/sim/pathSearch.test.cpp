// The path search against a plain one: the search as it was first written, on doubles and checked arrays. The two must
// agree in the route and in every cell they look at, since which of two equally short routes is taken decides matches.
#include <string>

#include "base/test.h"
#include "sim/content/data.h"
#include "sim/math/prng.h"
#include "sim/world/grid.h"
#include "sim/world/pathfind.h"
#include "tests/sim/helpers.h"

namespace cl::sim {

namespace {

/** What a search leaves behind. */
struct Outcome {
  /** The route, goal first; empty if there is none. */
  base::Array<double> cells;
  /** 1 for the cells that were closed. */
  base::Uint8Array closed;
};

class PlainSearch {
 public:
  PlainSearch(base::Ref<Grid> grid, base::Uint8Array nav, double goal)
      : nav(nav), cols(grid->cols), goal(goal), g(nav.length()), f(nav.length()), parent(nav.length()), seen(nav.length()), closed(nav.length()) {}

  Outcome run(double start) {
    reach(start, 0, -1);
    while (heap.length() > 0) {
      const double cur = pop();
      if (closed[cur] == 1) continue;
      closed.set(cur, 1);
      if (cur == goal) {
        const base::Array<double> cells;
        for (double c = cur; c != -1; c = parent[c]) cells.push(c);
        return {.cells = cells, .closed = closed};
      }
      for (double oy = -1; oy <= 1; oy++) {
        for (double ox = -1; ox <= 1; ox++) {
          if (ox == 0 && oy == 0) continue;
          const double nb = cur + oy * cols + ox;
          if (nav[nb] == 0 || closed[nb] == 1) continue;
          const bool diagonal = ox != 0 && oy != 0;
          if (diagonal && (nav[cur + ox] == 0 || nav[cur + oy * cols] == 0)) continue;
          const double cost = g[cur] + (diagonal ? 14 : 10);
          if (seen[nb] == 1 && cost >= g[nb]) continue;
          reach(nb, cost, cur);
        }
      }
    }
    return {.cells = {}, .closed = closed};
  }

 private:
  void reach(double c, double cost, double from) {
    const double dx = base::abs(base::mod(c, cols) - base::mod(goal, cols));
    const double dy = base::abs(base::floor(c / cols) - base::floor(goal / cols));
    seen.set(c, 1);
    g.set(c, cost);
    f.set(c, cost + 10 * (dx + dy) - 6 * base::min(dx, dy));
    parent.set(c, from);
    push(c);
  }
  /** Lower f first, then the deeper node, then the lower cell index. */
  bool before(double a, double b) const {
    if (f[a] != f[b]) return f[a] < f[b];
    if (g[a] != g[b]) return g[a] > g[b];
    return a < b;
  }
  void push(double c) {
    double i = heap.length();
    heap.push(c);
    while (i > 0) {
      const double p = base::shr(i - 1, 1);
      if (!before(c, heap[p])) break;
      heap.set(i, heap[p]);
      i = p;
    }
    heap.set(i, c);
  }
  double pop() {
    const double top = heap[0];
    const double last = *heap.pop();
    const double n = heap.length();
    if (n == 0) return top;
    double i = 0;
    for (;;) {
      double child = 2 * i + 1;
      if (child >= n) break;
      if (child + 1 < n && before(heap[child + 1], heap[child])) child++;
      if (!before(heap[child], last)) break;
      heap.set(i, heap[child]);
      i = child;
    }
    heap.set(i, last);
    return top;
  }

  base::Uint8Array nav;
  double cols;
  double goal;
  base::Float64Array g;
  base::Float64Array f;
  base::Float64Array parent;
  base::Uint8Array seen;
  base::Uint8Array closed;
  base::Array<double> heap;
};

struct Tally {
  double searched = 0;
  double unreachable = 0;
};

/** One query, asked with a used scratch; where it needed a search, the plain one must have done the same. */
void compare(base::Ref<Grid> grid, base::Ref<PathScratch> scratch, base::Ref<Prng> prng, double radius, Tally& tally) {
  const double sx = prng->next() * grid->width;
  const double sy = prng->next() * grid->height;
  const double gx = prng->next() * grid->width;
  const double gy = prng->next() * grid->height;
  const double generation = scratch->generation;
  const auto path = findPath(grid, scratch, sx, sy, gx, gy, radius);
  if (scratch->generation == generation) return;  // a straight line, or nowhere to go
  tally.searched++;
  const auto nav = navMaskFor(grid, radius)->nav;
  const double start = nearestNavCell(grid, sx, sy, gx, gy, 8, nav);
  const double goal = nearestNavCell(grid, gx, gy, sx, sy, 16, nav);
  const auto plain = PlainSearch(grid, nav, goal).run(start);
  const auto query = base::cat(sx, ",", sy, " to ", gx, ",", gy, " radius ", radius);
  if (plain.cells.length() == 0) {
    tally.unreachable++;
    test::equal(path, base::none, query);
  } else {
    test::ok(path, query);
    test::deepEqual(scratch->cells, plain.cells, query);
  }
  bool same = true;
  for (double c = 0; c < nav.length(); c++)
    same = same && (scratch->nodes[static_cast<std::size_t>(c)].stamp == 2 * scratch->generation + 1) == (plain.closed[c] == 1);
  test::ok(same, base::cat("the same cells were looked at: ", query));
}

base::Ref<Grid> gridOf(const std::string& id) {
  const auto map = loadMap(id);
  const auto rules = loadBalance()->structures;
  return buildGrid(map, map->structures.map([&](base::Ref<MapStructure> s) {
    return base::make<Footprint>({.x = s->x, .y = s->y, .r = base::field<base::Ref<StructureData>>(rules, base::str(s->kind))->radius});
  }));
}

/** A small grid whose nav cells are drawn at random: mazes, islands, whole areas of equally short routes. */
base::Ref<Grid> randomGrid(base::Ref<Grid> like, base::Ref<Prng> prng, double walls) {
  const auto g = base::make<Grid>(*like);
  g->nav = base::Uint8Array(like->nav.length());
  // One region: whether there is a way is for the search to find out.
  g->region = base::Int32Array(like->nav.length());
  for (double y = 1; y < g->rows - 1; y++) {
    for (double x = 1; x < g->cols - 1; x++) g->nav.set(y * g->cols + x, prng->next() < walls ? 0 : 1);
  }
  return g;
}

}  // namespace

CL_TEST("path search: random grids, dense and open, give the route and the visited cells of the plain search") {
  const auto like = buildGrid(tinyMap(), {});
  const auto prng = createPrng(17);
  Tally tally;
  for (const auto& walls : base::Array<double>{0.02, 0.1, 0.2, 0.3, 0.35, 0.4, 0.5}) {
    for (double n = 0; n < 6; n++) {
      const auto grid = randomGrid(like, prng, walls);
      const auto scratch = createPathScratch(grid);
      for (double i = 0; i < 12; i++) compare(grid, scratch, prng, 0.5, tally);
    }
  }
  test::ok(tally.searched > 300, base::cat("searches: ", tally.searched));
  test::ok(tally.unreachable > 50 && tally.unreachable < tally.searched - 100, base::cat("without a way: ", tally.unreachable));
}

CL_TEST("path search: every map, for each width of body") {
  const auto prng = createPrng(23);
  for (const auto& id : base::Array<std::string>{"backstreet", "district"}) {
    const auto grid = gridOf(id);
    const auto scratch = createPathScratch(grid);
    for (const auto& radius : base::Array<double>{0.5, 0.8, 1.2}) {
      Tally tally;
      for (double i = 0; i < 250; i++) compare(grid, scratch, prng, radius, tally);
      test::ok(tally.searched > 25, base::cat(id, " ", radius, ": ", tally.searched));
    }
  }
}

CL_TEST("path search: a scratch of another grid and a nav layer that touches the border are refused") {
  const auto grid = gridOf("district");
  const auto tiny = buildGrid(tinyMap(), {});
  const auto a = loadMap("district")->bases[0]->spawns[0];
  const auto b = loadMap("district")->bases[1]->spawns[0];
  test::ok(findPath(grid, createPathScratch(grid), a->x, a->y, b->x, b->y));
  test::throws([&] { findPath(grid, createPathScratch(tiny), a->x, a->y, b->x, b->y); }, "another grid");
  const auto open = randomGrid(tiny, createPrng(1), 0);
  for (double c = 0; c < open->nav.length(); c++) open->nav.set(c, 1);
  for (double y = 0; y < open->rows - 2; y++) open->nav.set(y * open->cols + 20, 0);
  test::throws([&] { findPath(open, createPathScratch(open), 2, 2, open->width - 2, 2); }, "border");
}

}  // namespace cl::sim
