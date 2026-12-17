// Single Drones must not stand still, nor walk back along the lane after attacking an Operative that vanished
// into the brush. A lane Drone without a target marches forward from where it
// is: it never walks back along the lane and never stands idle. Staged on the test map, then watched over whole
// waves on the real maps, with an Operative that baits the Drones off the lane and vanishes.
#include <string>
#include <tuple>

#include "base/inexact.h"
#include "base/test.h"
#include "sim/context.h"
#include "sim/systems/drones.h"
#include "sim/systems/step.h"
#include "sim/types.h"
#include "sim/world/entity.h"
#include "sim/world/grid.h"
#include "sim/world/world.h"
#include "tests/sim/helpers.h"

namespace cl::sim {

namespace {
struct Watch;
struct Finding;
struct RealMatchResult;
}  // namespace

static void watch(base::Ref<MatchContext> ctx, base::Ref<World> world, base::Map<double, base::Ref<Watch>> seen,
                  base::Array<base::Ref<Finding>> findings);
static std::string report(base::Array<base::Ref<Finding>> findings);
static base::Ref<RealMatchResult> realMatch(std::string mapId, std::string modeId);

/** Metres a Drone without a target may lose along its lane (bodies push each other a little). */
constexpr double BACK_TOLERANCE = 0.75;
/** Ticks a Drone may stand without a reason (a body in the way clears within this). */
constexpr double IDLE_TICKS = 45;

namespace {
struct Watch {
  /** Furthest progress along the route since the Drone was last without a target. */
  double best;
  double still;
  double x;
  double y;
};
CL_FIELDS(Watch, best, still, x, y);

struct Finding {
  double tick;
  double id;
  std::string what;
};
CL_FIELDS(Finding, tick, id, what);
}  // namespace

/** Watches every lane Drone for one tick that has just been stepped. */
static void watch(base::Ref<MatchContext> ctx, base::Ref<World> world, base::Map<double, base::Ref<Watch>> seen,
                  base::Array<base::Ref<Finding>> findings) {
  for (const auto& d : world->entities) {
    if (d->kind != EntityKind::drone || d->isSummon || d->lane < 0 || !d->alive || d->removed) continue;
    const auto route = ctx->routes[d->team][d->lane];
    const double prog = routeProgress(route, d->x, d->y);
    auto w = seen.get(d->id);
    if (!w) {
      w = base::make<Watch>({.best = prog, .still = 0, .x = d->x, .y = d->y});
      seen.set(d->id, *w);
    }
    const auto t = getEntity(world, d->targetId);
    const bool atEnd = d->routeIdx >= route.length() / 2;
    const bool held = d->cc != 0 || world->tick < d->busyUntil || d->dispTicks > 0;
    if (t || held) {
      // In a fight the Drone goes where its target is; the march is measured again from where the fight ends.
      w->best = -1;
    } else {
      if (w->best < 0) w->best = prog;
      if (prog < w->best - BACK_TOLERANCE) {
        findings.push(base::make<Finding>({.tick = world->tick,
                                           .id = d->id,
                                           .what = base::cat("walked back ", base::toFixed(w->best - prog, 2), " m without a target at (",
                                                             base::toFixed(d->x, 1), ", ", base::toFixed(d->y, 1), "), route point ", d->routeIdx)}));
        w->best = prog;
      }
      w->best = base::max(w->best, prog);
    }
    const bool fighting = t.has() && inAttackRange(d, *t);
    if (d->x == w->x && d->y == w->y && !fighting && !atEnd && !held)
      w->still++;
    else
      w->still = 0;
    if (w->still == IDLE_TICKS) {
      findings.push(base::make<Finding>(
          {.tick = world->tick,
           .id = d->id,
           .what =
               base::cat("stood still for ", IDLE_TICKS, " ticks at (", base::toFixed(d->x, 1), ", ", base::toFixed(d->y, 1), "), target ",
                         t ? base::cat(base::str(t->kind), " ", t->id, " at (", base::toFixed(t->x, 1), ", ", base::toFixed(t->y, 1), ")") : "none",
                         ", route point ", d->routeIdx)}));
    }
    w->x = d->x;
    w->y = d->y;
  }
}

static std::string report(base::Array<base::Ref<Finding>> findings) {
  return findings.slice(0, 8).map([](base::Ref<Finding> f) { return base::cat("tick ", f->tick, " Drone ", f->id, ": ", f->what); }).join("\n");
}

CL_TEST("drone march: a Drone baited off the lane goes on forward when its target vanishes, on the test map") {
  const auto s = scene();
  const auto d = createDrone(s->ctx, s->world, 0, 0, DroneType::melee, 14, 20);
  const auto foe = operative(s, 2);
  foe->maxHp = foe->hp = 1000000;
  while (d->x < 24) run(s, 1);
  // The Operative shows itself ahead and to the side; the Drone leaves the middle of the lane for it.
  place(s, foe, 36, 25.5);
  for (double i = 0; i < 30 * 8 && !(d->targetId == foe->id && inAttackRange(d, foe)); i++) run(s, 1);
  test::equal(d->targetId, foe->id, "the Drone took the Operative");
  // It backs off along the lane's edge, and the Drone follows it past several route points.
  place(s, foe, 43, 25.5);
  for (double i = 0; i < 30 * 8 && !inAttackRange(d, foe); i++) run(s, 1);
  test::equal(d->targetId, foe->id);
  test::ok(base::abs(d->y - 20) > 3 && d->x > 40,
           base::cat("the Drone followed along the lane's edge (", base::toFixed(d->x, 1), ", ", base::toFixed(d->y, 1), ")"));
  // The Operative vanishes (out of reach and out of sight).
  place(s, foe, 74, 22);
  const auto route = s->ctx->routes[0][0];
  const double from = routeProgress(route, d->x, d->y);
  double least = from;
  for (double i = 0; i < 30 * 4; i++) {
    run(s, 1);
    least = base::min(least, routeProgress(route, d->x, d->y));
  }
  test::ok(least > from - 0.1, base::cat("the Drone never walked back along the lane (lost ", base::toFixed(from - least, 2), " m)"));
  test::ok(routeProgress(route, d->x, d->y) > from + 1, "and marched on, towards the enemy Node ahead");
}

CL_TEST("drone march: a unit behind a wall is no target; the Drone marches on instead of standing at the wall") {
  const auto s = scene();
  // The alley above the lane is separated from it by a wall between x = 34 and x = 46. Team A sees the
  // Operative in the alley through a Drone standing in the alley's mouth; the Drone on the lane's upper edge
  // has it within its acquisition range, with the wall in between.
  const auto scout = createDrone(s->ctx, s->world, 0, 0, DroneType::melee, 34, 7);
  scout->speed = 0;
  scout->atkDamage = 0;
  const auto foe = operative(s, 2);
  foe->maxHp = foe->hp = 1000000;
  place(s, foe, 40, 7.5);
  const auto d = createDrone(s->ctx, s->world, 0, 0, DroneType::melee, 38, 15);
  const base::Array<base::Ref<Finding>> findings;
  const base::Map<double, base::Ref<Watch>> seen;
  bool targeted = false;
  for (double i = 0; i < 30 * 12; i++) {
    run(s, 1);
    watch(s->ctx, s->world, seen, findings);
    targeted = targeted || d->targetId == foe->id;
  }
  test::equal(targeted, false, "the Drone did not take the Operative behind the wall");
  const auto mine = findings.filter([&](base::Ref<Finding> f) { return f->id == d->id; });
  test::equal(mine.length(), 0, report(mine));
  test::ok(d->x > 41, base::cat("the Drone marched on (it is at ", base::toFixed(d->x, 1), ", ", base::toFixed(d->y, 1), ")"));
}

namespace {
struct RealMatchResult {
  base::Ref<MatchContext> ctx;
  base::Ref<World> world;
};
CL_FIELDS(RealMatchResult, ctx, world);
}  // namespace

static base::Ref<RealMatchResult> realMatch(std::string mapId, std::string modeId) {
  const auto ctx = createContext(loadMap(mapId), loadBalance(), loadModes()[modeId]);
  return base::make<RealMatchResult>({.ctx = ctx, .world = createWorld(ctx, 1)});
}

CL_TESTS() {
  for (const auto& [mapId, modeId] : base::Array<std::tuple<std::string, std::string>>{{"backstreet", "1v1"}, {"district", "4v4"}}) {
    test::add(base::cat("drone march: four minutes of waves on ", mapId, ", nobody playing: no Drone stands idle or walks back"), [=] {
      const auto realMatchResult = realMatch(mapId, modeId);
      const auto ctx = realMatchResult->ctx;
      const auto world = realMatchResult->world;
      const base::Array<base::Ref<Finding>> findings;
      const base::Map<double, base::Ref<Watch>> seen;
      for (double i = 0; i < 30 * 240; i++) {
        step(ctx, world);
        watch(ctx, world, seen, findings);
      }
      test::ok(seen.size() > 20, "waves were watched");
      test::equal(findings.length(), 0, report(findings));
    });

    test::add(base::cat("drone march: an Operative baits team B's Drones off the lane on ", mapId, " and vanishes, again and again"), [=] {
      const auto realMatchResult = realMatch(mapId, modeId);
      const auto ctx = realMatchResult->ctx;
      const auto world = realMatchResult->world;
      const auto me = *getEntity(world, world->players[0]->entityId);
      const auto home = base::make<Point>({.x = me->x, .y = me->y});
      const auto put = [&](double x, double y) {
        me->x = me->prevX = x;
        me->y = me->prevY = y;
        me->path = base::Array<double>{};
        me->pathIdx = 0;
        refreshDerived(ctx, world);
      };
      const base::Array<base::Ref<Finding>> findings;
      const base::Map<double, base::Ref<Watch>> seen;
      double baits = 0;
      // The baits keep their place in the wave rhythm: counted as if the first wave came at 10 s, the time the
      // schedule was set up with (the first wave comes later since 2026-11-23).
      const double shift = ctx->rules->drones->firstWave - 10 * ctx->rules->tickRate;
      for (double i = 0; i < 30 * 200 + shift; i++) {
        // Team A's own Drones are taken out, so that team B's wave meets nobody but the Operative.
        for (const auto& e : world->entities) {
          if (e->kind == EntityKind::drone && e->team == 0 && !e->isSummon && e->lane >= 0 && e->alive) {
            e->alive = false;
            e->removed = true;
          }
        }
        me->hp = me->maxHp;
        const double t = world->tick - shift;
        const double phase = t < 0 ? -1 : base::mod(t, 300);
        if (phase == 0) {
          // Shows itself ahead of the lead Drone of a lane, well to the side of the lane.
          const double lane = base::mod(t / 300, ctx->routes[1].length());
          const auto route = ctx->routes[1][lane];
          base::Opt<base::Ref<Entity>> lead = base::none;
          double leadProg = -1;
          for (const auto& e : world->entities) {
            if (e->kind != EntityKind::drone || e->team != 1 || e->lane != lane || !e->alive || e->removed) continue;
            const double p = routeProgress(route, e->x, e->y);
            if (p > leadProg) {
              leadProg = p;
              lead = e;
            }
          }
          const double k = lead ? base::min(route.length() / 2 - 2, lead->routeIdx) : -1;
          if (lead && k >= 1) {
            const double ux = route[k * 2] - route[k * 2 - 2];
            const double uy = route[k * 2 + 1] - route[k * 2 - 1];
            const double len = base::truthyOr(base::inexact::hypot(ux, uy), 1);
            const double side = base::mod(baits, 2) == 0 ? 1 : -1;
            for (const auto& lateral : base::Array<double>{7, 6, 5, 4, 3}) {
              const double x = lead->x + (ux / len) * 5 - (uy / len) * lateral * side;
              const double y = lead->y + (uy / len) * 5 + (ux / len) * lateral * side;
              if (!isNav(ctx->grid, x, y, me->radius)) continue;
              put(x, y);
              baits++;
              break;
            }
          }
        } else if (phase == 120) {
          put(home->x, home->y);
        }
        step(ctx, world);
        watch(ctx, world, seen, findings);
      }
      test::ok(baits >= 8, base::cat("the Operative baited ", baits, " times"));
      test::equal(findings.length(), 0, report(findings));
    });
  }
}

}  // namespace cl::sim
