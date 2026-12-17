// Drones wait a bit before they spawn. The first wave leaves a few
// seconds after an Operative that walked from its spawn has reached the middle of its lane; later waves keep
// their rhythm.
#include <string>

#include "base/inexact.h"
#include "base/test.h"
#include "sim/context.h"
#include "sim/systems/step.h"
#include "sim/world/pathfind.h"
#include "sim/world/world.h"
#include "tests/sim/helpers.h"

namespace cl::sim {

static base::Ref<Point> middle(base::Array<base::Ref<Point>> w);

/** The point halfway along a lane's waypoints. */
static base::Ref<Point> middle(base::Array<base::Ref<Point>> w) {
  double total = 0;
  for (double i = 1; i < w.length(); i++) {
    total += base::inexact::hypot(w[i]->x - w[i - 1]->x, w[i]->y - w[i - 1]->y);
  }
  double left = total / 2;
  for (double i = 1; i < w.length(); i++) {
    const double seg = base::inexact::hypot(w[i]->x - w[i - 1]->x, w[i]->y - w[i - 1]->y);
    if (left <= seg) {
      return base::make<Point>(
          {.x = w[i - 1]->x + ((w[i]->x - w[i - 1]->x) * left) / seg, .y = w[i - 1]->y + ((w[i]->y - w[i - 1]->y) * left) / seg});
    }
    left -= seg;
  }
  return w[w.length() - 1];
}

CL_TESTS() {
  for (const auto& mode : base::Array<std::string>{"4v4", "2v2", "1v1"}) {
    test::add(base::cat("first wave (", mode, "): every Operative reaches the middle of its lane a few seconds before the first Drones leave"), [=] {
      const auto data = loadModes()[mode];
      const auto ctx = createContext(loadMap(data->maps[0]), loadBalance(), data);
      const double hz = ctx->rules->tickRate;
      const double first = ctx->rules->drones->firstWave;
      const auto scratch = createPathScratch(ctx->grid);
      double slowest = 0;
      for (const auto& lane : ctx->map->lanes) {
        const auto mid = middle(lane->waypoints);
        for (const auto& base_ : ctx->bases) {
          for (const auto& spawn : base_->spawns) {
            const auto path = findPath(ctx->grid, scratch, spawn->x, spawn->y, mid->x, mid->y, ctx->rules->operative->radius);
            test::ok(path, "the lane's middle is reachable");
            slowest = base::max(slowest, pathLength(spawn->x, spawn->y, *path) / ctx->rules->operative->speed);
          }
        }
      }
      test::ok(first >= slowest + 2 * hz && first <= slowest + 8 * hz,
               base::cat("first wave at ", first / hz, " s, the slowest walk takes ", base::toFixed(slowest / hz, 1), " s"));
      test::equal(ctx->rules->drones->waveInterval, 30 * hz, "later waves every 30 s");

      const auto world = createWorld(ctx, 1);
      const auto drones = [&]() -> double {
        return world->entities.filter([&](base::Ref<Entity> e) { return e->kind == EntityKind::drone && e->alive; }).length();
      };
      while (world->tick < first) step(ctx, world);
      test::equal(drones(), 0, "no Drone before the first wave");
      step(ctx, world);
      test::ok(drones() > 0, "the first wave leaves on time");
    });
  }
}

}  // namespace cl::sim
