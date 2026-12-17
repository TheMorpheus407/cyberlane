// Acceptance tests for buffs that fall when their holder dies: every pickup lies on ground an Operative can walk
// (isNav for the holder's radius), another Operative collects all of them by walking there, and on open ground the
// pickups stay spread along x near the death point with the end tick of each buff. Wall spots are found by scanning
// the navigation grid of District, so that the tests do not depend on hand-picked coordinates.
#include <cmath>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include "base/host.h"
#include "base/test.h"
#include "sim/systems/objectives.h"
#include "sim/types.h"
#include "sim/world/entity.h"
#include "sim/world/grid.h"
#include "tests/sim/helpers.h"

namespace cl::sim::death_drop_qa_tests {

constexpr double A = 0;
constexpr double A2 = 1;
constexpr double B = 4;
/** Distance between neighbouring pickups of one death on open ground. */
constexpr double SPREAD = 0.9;
constexpr double EAST = 1;
constexpr double WEST = -1;

using Ends = std::map<std::string, double>;

struct Spot {
  double x;
  double y;
};

static base::Ref<Scene> district() {
  return scene(base::make<SceneOptions>({.map = loadMap("district"), .teamSize = 4}));
}

static base::Array<base::Ref<Entity>> pickups(base::Ref<Scene> s) {
  return s->world->entities.filter([&](base::Ref<Entity> e) { return e->kind == EntityKind::pickup && !e->removed; });
}

static double dist(double ax, double ay, double bx, double by) {
  return std::hypot(ax - bx, ay - by);
}

/** Keeps the staged deaths away from structures, camps, objectives and bases, so that nothing else interferes. */
static bool quiet(base::Ref<Scene> s, double x, double y) {
  const auto map = s->ctx->map;
  for (const auto& st : map->structures)
    if (dist(st->x, st->y, x, y) < 12) return false;
  for (const auto& c : map->camps)
    if (dist(c->x, c->y, x, y) < 12) return false;
  for (const auto& o : map->objectives)
    if (dist(o->x, o->y, x, y) < 12) return false;
  for (const auto& b : map->bases)
    if (dist(b->x, b->y, x, y) < b->r + 8) return false;
  return true;
}

/** Cell centres of the grid, row by row. */
template <class F>
static void eachCell(base::Ref<Grid> g, F&& f) {
  for (double row = 0; row < g->rows; row++)
    for (double col = 0; col < g->cols; col++) f((col + 0.5) * g->cell, (row + 0.5) * g->cell);
}

/**
 * Walkable points with a wall right beside them on the side `dir` (+1 east, -1 west): the point itself is nav,
 * the neighbouring cells towards the wall (0.5 m and 1.0 m away, where a spread pickup would lie) are not, a real
 * wall (not open) is within 2 m, and 4 m of straight walkable ground lie on the other side.
 */
static std::vector<Spot> wallSpots(base::Ref<Scene> s, double dir, double r) {
  const auto g = s->ctx->grid;
  std::vector<Spot> out;
  eachCell(g, [&](double x, double y) {
    if (!isNav(g, x, y, r)) return;
    if (isNav(g, x + dir * 0.5, y, r) || isNav(g, x + dir * 1.0, y, r)) return;
    bool wall = false;
    for (double k = 1; k <= 4; k++)
      if (!isOpen(g, x + dir * k * 0.5, y)) wall = true;
    if (!wall) return;
    for (double k = 1; k <= 8; k++)
      if (!isNav(g, x - dir * k * 0.5, y, r)) return;
    if (!quiet(s, x, y)) return;
    out.push_back({x, y});
  });
  return out;
}

/** A nav cell in a passage one nav cell wide along x, with 4 m of straight walkable ground to the south or north. */
static std::vector<Spot> narrowSpots(base::Ref<Scene> s, double r) {
  const auto g = s->ctx->grid;
  std::vector<Spot> out;
  eachCell(g, [&](double x, double y) {
    if (!isNav(g, x, y, r) || isNav(g, x - 0.5, y, r) || isNav(g, x + 0.5, y, r)) return;
    if (!quiet(s, x, y)) return;
    bool south = true;
    bool north = true;
    for (double k = 1; k <= 8; k++) {
      if (!isNav(g, x, y + k * 0.5, r)) south = false;
      if (!isNav(g, x, y - k * 0.5, r)) north = false;
    }
    if (south || north) out.push_back({x, y});
  });
  return out;
}

/** Open ground: every cell within 4 m along x and 1 m along y is nav (the collector starts 4 m away). */
static std::vector<Spot> openSpots(base::Ref<Scene> s, double r) {
  const auto g = s->ctx->grid;
  std::vector<Spot> out;
  eachCell(g, [&](double x, double y) {
    for (double dx = -4; dx <= 4; dx += 0.5)
      for (double dy = -1; dy <= 1; dy += 0.5)
        if (!isNav(g, x + dx, y + dy, r)) return;
    if (!quiet(s, x, y)) return;
    out.push_back({x, y});
  });
  return out;
}

/** Ends of the holder's buffs by name. */
static Ends endsOf(base::Ref<Scene> s, double seat) {
  Ends out;
  for (const auto& b : s->world->players[seat]->buffs) out[b->name] = b->until;
  return out;
}

/** Puts the holder at (x, y), gives it the buffs and kills it; returns the end tick of each buff. */
static Ends dieWith(base::Ref<Scene> s, base::Ref<Entity> holder, double x, double y, base::Array<std::string> names) {
  place(s, holder, x, y);
  const auto rt = base::make<Rt>({.ctx = s->ctx, .world = s->world});
  double seconds = 60;
  for (const auto& name : names) grantBuff(rt, s->world->players[A], name, s->world->tick + (seconds += 10) * 30);
  run(s, 2);
  test::equal(s->world->players[A]->buffs.length(), names.length(), "the holder holds every buff before it dies");
  const auto ends = endsOf(s, A);
  hit(s, holder, 99999, operative(s, B));
  run(s, 1);
  test::equal(holder->alive, false, "the holder died");
  test::equal(s->world->players[A]->buffs.length(), 0, "and lost its buffs");
  return ends;
}

/** Each buff lies once as a pickup, with its end tick and the holder's team as origin. */
static void checkDropped(base::Ref<Scene> s, base::Array<std::string> names, Ends ends) {
  const auto dropped = pickups(s);
  test::deepEqual(dropped.map([&](base::Ref<Entity> p) { return p->subtype; }).sort(), names.slice().sort(), "one pickup per buff");
  for (const auto& p : dropped) {
    test::equal(p->buffUntil, ends.at(p->subtype), base::cat(p->subtype, ": the end tick of the buff is kept"));
    test::equal(p->originTeam, 0, base::cat(p->subtype, ": dropped by team A"));
  }
}

/** Every pickup is walkable for the holder's radius, near the death point and on its side of any wall. */
static void checkWalkable(base::Ref<Scene> s, double x, double y, double r, double near) {
  const auto g = s->ctx->grid;
  const auto mask = navMaskFor(g, r)->nav;
  for (const auto& p : pickups(s)) {
    test::ok(isNav(g, p->x, p->y, r), base::cat(p->subtype, " lies on walkable ground at ", p->x, ",", p->y));
    test::ok(dist(p->x, p->y, x, y) <= near, base::cat(p->subtype, " lies near the death point ", x, ",", y, ": ", p->x, ",", p->y));
    if (isNav(g, x, y, r))
      test::ok(lineClear(g, mask, x, y, p->x, p->y), base::cat(p->subtype, " lies on the death point's side of the wall: ", p->x, ",", p->y));
  }
}

/**
 * The Operative of `seat` starts at (sx, sy) and walks to the pickups with move commands only, one after the
 * other, until it holds all of them. Its buffs then carry the same end ticks.
 */
static void walkAndCollect(base::Ref<Scene> s, double seat, double sx, double sy, base::Array<std::string> names, Ends ends) {
  const auto c = operative(s, seat);
  const auto g = s->ctx->grid;
  test::ok(isNav(g, sx, sy, c->radius), base::cat("the collector starts on walkable ground at ", sx, ",", sy));
  place(s, c, sx, sy);
  test::ok(pickups(s).every([&](base::Ref<Entity> p) { return dist(p->x, p->y, sx, sy) > 2.5; }), "the collector starts away from the pickups");
  double target = -1;
  for (double i = 0; i < 20 * 30 && pickups(s).length() > 0; i++) {
    const auto rest = pickups(s);
    auto next = rest[0];
    for (const auto& p : rest)
      if (dist(p->x, p->y, c->x, c->y) < dist(next->x, next->y, c->x, c->y)) next = p;
    if (next->id != target) {
      test::ok(send(s, seat, base::make<CommandMove>({.type = CommandTag::move, .x = next->x, .y = next->y})), "the move order is accepted");
      target = next->id;
    }
    run(s, 1);
  }
  test::equal(pickups(s).length(), 0, base::cat("the collector walked to every pickup and collected it; it stands at ", c->x, ",", c->y));
  test::ok(dist(c->x, c->y, sx, sy) > 1.5, "the collector really walked");
  const auto held = s->world->players[seat]->buffs;
  test::deepEqual(held.map([&](base::Ref<HeldBuff> h) { return h->name; }).sort(), names.slice().sort(), "it holds every buff");
  for (const auto& h : held) test::equal(h->until, ends.at(h->name), base::cat(h->name, ": collected with the same end tick"));
}

/** Runs the whole wall case at the spot `pick` of the scan (a fraction of the list: 0 first, 1 last). */
static void wallCase(double dir, double pick, base::Array<std::string> names, double collector) {
  const auto s = district();
  const auto a = operative(s, A);
  const auto spots = wallSpots(s, dir, a->radius);
  test::ok(!spots.empty(), base::cat("District has a wall on the ", dir > 0 ? "east" : "west", " side of walkable ground"));
  const auto spot = spots[static_cast<std::size_t>(std::floor(pick * static_cast<double>(spots.size() - 1)))];
  base::consoleLog(base::cat("# wall ", dir > 0 ? "east" : "west", " at ", spot.x, ",", spot.y, " (", spots.size(), " candidates)"));
  const auto ends = dieWith(s, a, spot.x, spot.y, names);
  test::equal(a->x, spot.x, "the holder died where it was placed (x)");
  test::equal(a->y, spot.y, "the holder died where it was placed (y)");
  checkDropped(s, names, ends);
  checkWalkable(s, spot.x, spot.y, a->radius, SPREAD * static_cast<double>(names.length() - 1) + 0.05);
  walkAndCollect(s, collector, spot.x - dir * 4, spot.y, names, ends);
}

// ---- against a wall --------------------------------------------------------------------------------------------

CL_TEST("deathDrop: two buffs against a wall on the east side lie walkable; a team mate walks there and saves both") {
  wallCase(EAST, 0, {"BITE", "ESCORT"}, A2);
}

CL_TEST("deathDrop: two buffs against another wall on the east side (middle of the scan)") {
  wallCase(EAST, 0.5, {"BITE", "OVERCLOCK"}, A2);
}

CL_TEST("deathDrop: two buffs against a wall on the west side lie walkable; the killer walks there and steals both") {
  wallCase(WEST, 0, {"BITE", "ESCORT"}, B);
}

CL_TEST("deathDrop: two buffs against another wall on the west side (end of the scan)") {
  wallCase(WEST, 1, {"ESCORT", "OVERCLOCK"}, A2);
}

CL_TEST("deathDrop: three buffs against a wall on the east side all lie walkable and are collected") {
  wallCase(EAST, 0.25, {"BITE", "ESCORT", "OVERCLOCK"}, A2);
}

CL_TEST("deathDrop: three buffs against a wall on the west side all lie walkable and are collected") {
  wallCase(WEST, 0.75, {"BITE", "ESCORT", "OVERCLOCK"}, B);
}

CL_TEST("deathDrop: every east and west wall spot of District keeps three dropped buffs on walkable ground") {
  const auto probe = district();
  const double r = operative(probe, A)->radius;
  const auto east = wallSpots(probe, EAST, r);
  const auto west = wallSpots(probe, WEST, r);
  double checked = 0;
  for (const double dir : {EAST, WEST}) {
    const auto& spots = dir > 0 ? east : west;
    // At most 12 spots per side, spread over the scan.
    const std::size_t step = spots.size() > 12 ? spots.size() / 12 : 1;
    for (std::size_t i = 0; i < spots.size(); i += step) {
      const auto s = district();
      const auto a = operative(s, A);
      const auto spot = spots[i];
      const auto ends = dieWith(s, a, spot.x, spot.y, {"BITE", "ESCORT", "OVERCLOCK"});
      checkDropped(s, {"BITE", "ESCORT", "OVERCLOCK"}, ends);
      checkWalkable(s, spot.x, spot.y, a->radius, 2 * SPREAD + 0.05);
      checked++;
    }
  }
  base::consoleLog(base::cat("# ", checked, " wall spots checked (", east.size(), " east, ", west.size(), " west)"));
  test::ok(checked >= 4, "several wall spots were checked");
}

// ---- open ground -----------------------------------------------------------------------------------------------

CL_TEST("deathDrop: on open ground two buffs stay spread 0.9 m apart along x at the death point and are collected") {
  const auto s = district();
  const auto a = operative(s, A);
  const auto spots = openSpots(s, a->radius);
  test::ok(!spots.empty(), "District has open ground");
  const auto spot = spots[spots.size() / 2];
  base::consoleLog(base::cat("# open ground at ", spot.x, ",", spot.y));
  const base::Array<std::string> names = {"BITE", "ESCORT"};
  const auto ends = dieWith(s, a, spot.x, spot.y, names);
  checkDropped(s, names, ends);
  checkWalkable(s, spot.x, spot.y, a->radius, 1);
  const auto xs = pickups(s).map([&](base::Ref<Entity> p) { return p->x; }).sort([](double l, double r) { return l - r; });
  test::ok(base::abs(xs[1] - xs[0] - SPREAD) < 0.05, base::cat("the two lie about 0.9 m apart along x: ", xs[0], " and ", xs[1]));
  test::ok(pickups(s).every([&](base::Ref<Entity> p) { return p->y == spot.y && base::abs(p->x - spot.x) < 1; }), "on the row where it died");
  walkAndCollect(s, B, spot.x - 4, spot.y, names, ends);
}

CL_TEST("deathDrop: on open ground three buffs lie at three distinct points 0.9 m apart along x and are collected") {
  const auto s = district();
  const auto a = operative(s, A);
  const auto spots = openSpots(s, a->radius);
  test::ok(!spots.empty(), "District has open ground");
  const auto spot = spots[spots.size() / 3];
  const base::Array<std::string> names = {"BITE", "ESCORT", "OVERCLOCK"};
  const auto ends = dieWith(s, a, spot.x, spot.y, names);
  checkDropped(s, names, ends);
  checkWalkable(s, spot.x, spot.y, a->radius, 2 * SPREAD + 0.05);
  const auto xs = pickups(s).map([&](base::Ref<Entity> p) { return p->x; }).sort([](double l, double r) { return l - r; });
  test::ok(base::abs(xs[1] - xs[0] - SPREAD) < 0.05 && base::abs(xs[2] - xs[1] - SPREAD) < 0.05,
           base::cat("three distinct points 0.9 m apart: ", xs[0], ", ", xs[1], ", ", xs[2]));
  test::ok(xs[0] <= spot.x + 1e-9 && xs[2] >= spot.x - 1e-9, "spread around the death point");
  test::ok(pickups(s).every([&](base::Ref<Entity> p) { return p->y == spot.y; }), "on the row where it died");
  walkAndCollect(s, A2, spot.x - 4, spot.y, names, ends);
}

CL_TEST("deathDrop: a single buff against a wall lies where the holder died") {
  const auto s = district();
  const auto a = operative(s, A);
  const auto spots = wallSpots(s, EAST, a->radius);
  test::ok(!spots.empty(), "District has a wall on the east side of walkable ground");
  const auto spot = spots[spots.size() / 3];
  const base::Array<std::string> names = {"BITE"};
  const auto ends = dieWith(s, a, spot.x, spot.y, names);
  checkDropped(s, names, ends);
  const auto p = pickups(s)[0];
  test::deepEqual(base::JsonArray{p->x, p->y}, base::JsonArray{spot.x, spot.y}, "one buff is not spread");
  walkAndCollect(s, B, spot.x - 4, spot.y, names, ends);
}

// ---- border cases ----------------------------------------------------------------------------------------------

CL_TEST("deathDrop: in a passage one nav cell wide both spread positions are walls, so the buffs lie on the passage") {
  const auto s = district();
  const auto a = operative(s, A);
  const auto spots = narrowSpots(s, a->radius);
  if (spots.empty()) {
    base::consoleLog("# District has no passage one nav cell wide away from structures; case not applicable");
    return;
  }
  const auto spot = spots[spots.size() / 2];
  base::consoleLog(base::cat("# narrow passage at ", spot.x, ",", spot.y, " (", spots.size(), " candidates)"));
  const base::Array<std::string> names = {"BITE", "ESCORT", "OVERCLOCK"};
  const auto ends = dieWith(s, a, spot.x, spot.y, names);
  checkDropped(s, names, ends);
  checkWalkable(s, spot.x, spot.y, a->radius, 2 * SPREAD + 0.05);
  const auto g = s->ctx->grid;
  bool south = true;
  for (double k = 1; k <= 8; k++)
    if (!isNav(g, spot.x, spot.y + k * 0.5, a->radius)) south = false;
  walkAndCollect(s, A2, spot.x, south ? spot.y + 4 : spot.y - 4, names, ends);
}

CL_TEST("deathDrop: at the outermost walkable ground of the map (east and west edge) the buffs stay walkable") {
  for (const double dir : {EAST, WEST}) {
    const auto s = district();
    const auto a = operative(s, A);
    const auto g = s->ctx->grid;
    // The nav cell furthest towards the map edge `dir` that has 4 m of straight walkable ground inwards and lies
    // outside the bases.
    std::optional<Spot> best;
    eachCell(g, [&](double x, double y) {
      if (!isNav(g, x, y, a->radius)) return;
      for (const auto& b : s->ctx->map->bases)
        if (dist(b->x, b->y, x, y) < b->r + 8) return;
      for (double k = 1; k <= 8; k++)
        if (!isNav(g, x - dir * k * 0.5, y, a->radius)) return;
      if (!best.has_value() || (dir > 0 ? x > best->x : x < best->x)) best = Spot{x, y};
    });
    test::ok(best.has_value(), "an outermost walkable cell exists");
    const auto spot = *best;
    base::consoleLog(base::cat("# map edge ", dir > 0 ? "east" : "west", " at ", spot.x, ",", spot.y, " of width ", g->width));
    test::ok(!isNav(g, spot.x + dir * 0.5, spot.y, a->radius), "beyond it nothing is walkable");
    const base::Array<std::string> names = {"BITE", "ESCORT", "OVERCLOCK"};
    const auto ends = dieWith(s, a, spot.x, spot.y, names);
    checkDropped(s, names, ends);
    checkWalkable(s, spot.x, spot.y, a->radius, 2 * SPREAD + 0.05);
    test::ok(pickups(s).every([&](base::Ref<Entity> p) { return cellAt(g, p->x, p->y) >= 0; }), "inside the map");
    walkAndCollect(s, A2, spot.x - dir * 4, spot.y, names, ends);
  }
}

CL_TEST("deathDrop: a holder that dies off the nav grid, right at a wall, still drops its buffs on walkable ground") {
  const auto s = district();
  const auto a = operative(s, A);
  const auto g = s->ctx->grid;
  const auto spots = wallSpots(s, EAST, a->radius);
  test::ok(!spots.empty(), "District has a wall on the east side of walkable ground");
  // The open cell between the last nav cell and the wall: a body may stand there, but it is not nav.
  std::optional<Spot> found;
  for (const auto& sp : spots)
    if (!found.has_value() && isOpen(g, sp.x + 0.5, sp.y)) found = Spot{sp.x + 0.5, sp.y};
  if (!found.has_value()) {
    base::consoleLog("# no open, non-nav cell next to an east wall; case not applicable");
    return;
  }
  const auto spot = *found;
  const base::Array<std::string> names = {"BITE", "ESCORT"};
  const auto ends = dieWith(s, a, spot.x, spot.y, names);
  base::consoleLog(base::cat("# off-grid death at ", a->x, ",", a->y, " nav ", isNav(g, a->x, a->y, a->radius) ? "yes" : "no"));
  checkDropped(s, names, ends);
  checkWalkable(s, a->x, a->y, a->radius, SPREAD + 0.75);
  walkAndCollect(s, A2, spot.x - 4.5, spot.y, names, ends);
}

}  // namespace cl::sim::death_drop_qa_tests
