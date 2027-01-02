// What is drawn while a view is late, and the way back once it is there (client/game/lateViews).
#include "client/game/lateViews.h"

#include "base/test.h"
#include "league/content.h"
#include "sim/context.h"
#include "sim/view/types.h"
#include "sim/view/view.h"
#include "sim/world/grid.h"
#include "sim/world/world.h"

namespace cl::client {

namespace {

constexpr double WINDOW = 3;
/** Metres per second and per tick of the unit in these tests. */
constexpr double SPEED = 6;
constexpr double STEP = SPEED / 30;

/** One unit that walks along the x axis and is seen in every window. */
struct Scene {
  base::Ref<league::MatchContent> content = league::loadContent("backstreet", "1v1");
  base::Ref<sim::MatchContext> ctx = sim::createContext(content->map, content->balance, content->mode);
  base::Ref<sim::PlayerView> empty = sim::buildPlayerView(ctx, sim::createWorld(ctx, 1), 0);
  base::Ref<sim::EntityView> figure = *empty->entities.find([](base::Ref<sim::EntityView> e) { return e->kind == sim::EntityViewKind::operative; });
  base::Ref<Nav> nav = base::create<Nav>(ctx->map, ctx->balance, sim::TeamName::A);
  base::Ref<Timeline> timeline = base::create<Timeline>(30, WINDOW);
  base::Ref<LateViews> late = base::create<LateViews>(nav, 30);
  double x = 0;
  double y = 0;

  /** Starts where the way along x is walkable (for a shot: open) for `free` metres and then, if asked for, blocked. */
  explicit Scene(double free = 8, bool wall = false, bool shot = false) {
    const auto g = nav->grid;
    const auto open = [&](double ax, double ay, double length) {
      return sim::lineClear(g, shot ? g->open : g->nav, ax, ay, ax + length, ay);
    };
    for (double cy = 2; cy < g->height - 2 && x == 0; cy += g->cell)
      for (double cx = 2; cx < g->width - free - 3 && x == 0; cx += g->cell)
        if (open(cx, cy, free) && (!wall || !open(cx, cy, free + g->cell))) {
          x = cx;
          y = cy;
        }
    test::ok(x > 0, "the map has such a place");
  }

  base::Ref<sim::EntityView> unit(double at) const {
    const auto e = base::make<sim::EntityView>(*figure);
    e->id = 900;
    e->x = at;
    e->y = y;
    e->moveSpeed = SPEED;
    return e;
  }

  void view(double tick, base::Array<base::Ref<sim::EntityView>> units, base::Array<sim::ViewEvent> events = {}) const {
    const auto v = base::make<sim::PlayerView>(*empty);
    v->tick = tick;
    v->entities = units;
    v->events = events;
    timeline->push(v, tick * 1000 / 30);
  }

  base::Null<base::Ref<EntityState>> drawn(double tick, double id = 900) const {
    const auto s = late->draw(timeline, tick, 1).find([&](base::Ref<EntityState> state) { return state->e->id == id; });
    return s ? base::Null<base::Ref<EntityState>>(*s) : base::none;
  }
};

/** How far the unit of two views goes on past the second. */
double wentOn(const Scene& s, base::Ref<sim::EntityView> first, base::Ref<sim::EntityView> second) {
  s.view(3, {first});
  s.view(6, {second});
  test::equal(s.drawn(6)->x, second->x);
  s.drawn(8);
  return s.drawn(20)->x - second->x;
}

}  // namespace

CL_TEST("late view: a walking unit goes on at its pace, slows down and stands after 100 ms") {
  const Scene s;
  s.view(3, {s.unit(s.x)});
  s.view(6, {s.unit(s.x + 3 * STEP)});
  double last = s.drawn(6)->x;
  double pace = STEP / 4;
  for (double tick = 6.25; tick <= 12; tick += 0.25) {
    const auto at = *s.drawn(tick);
    const double step = at->x - last;
    test::ok(step <= pace + 1e-9 && step >= -1e-9, base::cat("no faster than before at ", tick));
    if (tick <= 8) test::ok(base::abs(step - STEP / 4) < 1e-9, "full pace at first");
    if (tick > 9) test::ok(step == 0, "and then it stands");
    if (tick < 9) test::equal(at->dx, 1, "it keeps facing where it walks");
    pace = base::max(step, 0);
    last = at->x;
  }
  test::ok(base::abs(last - (s.x + 5.5 * STEP)) < 1e-9);
}

CL_TEST("late view: what stood, is held, casts, dashed or has just begun to walk stays where it is") {
  const auto with = [](base::Fn<void(base::Ref<sim::EntityView>)> change, double moved = 3 * STEP) {
    const Scene s;
    const auto second = s.unit(s.x + moved);
    change(second);
    return wentOn(s, s.unit(s.x), second);
  };
  test::ok(with([](base::Ref<sim::EntityView>) {}) > 2 * STEP, "walking on");
  test::equal(with([](base::Ref<sim::EntityView>) {}, 0), 0);
  test::equal(with([](base::Ref<sim::EntityView>) {}, STEP), 0);
  test::equal(with([](base::Ref<sim::EntityView>) {}, 9 * STEP), 0);
  test::equal(with([](base::Ref<sim::EntityView> e) { e->disabled = true; }), 0);
  test::equal(with([](base::Ref<sim::EntityView> e) { e->rooted = true; }), 0);
  test::equal(with([](base::Ref<sim::EntityView> e) { e->inert = true; }), 0);
  test::equal(with([](base::Ref<sim::EntityView> e) { e->casting = base::make<sim::CastingView>({}); }), 0);
}

CL_TEST("late view: a unit at a wall is not carried into it") {
  const Scene s(3 * STEP + 0.3, true);
  const double on = wentOn(s, s.unit(s.x), s.unit(s.x + 3 * STEP));
  test::ok(on < 2.5 * STEP, base::cat("it went on ", on, " m"));
  test::ok(sim::lineClear(s.nav->grid, s.nav->grid->nav, s.x, s.y, s.x + 3 * STEP + on, s.y));
}

CL_TEST("late view: a shot flies on, no further than it can and not past its target") {
  const Scene s;
  const auto shot = [&](double at) {
    const auto e = s.unit(at);
    e->id = 901;
    e->kind = sim::EntityViewKind::projectile;
    e->subtype = "program";
    e->vx = 24;
    e->rangeLeft = 1;
    return e;
  };
  // A Program's shot says itself how fast it flies: one view is enough.
  s.view(3, {shot(s.x)});
  test::ok(base::abs(s.drawn(20, 901)->x - s.x - 1) < 1e-9);
  const Scene t;
  const auto basic = [&](double at) {
    const auto e = t.unit(at);
    e->id = 901;
    e->kind = sim::EntityViewKind::projectile;
    e->subtype = "basic";
    e->targetId = 900;
    return e;
  };
  const auto target = t.unit(t.x + 4);
  t.view(3, {basic(t.x), target});
  t.view(6, {basic(t.x + 2.5), target});
  const double end = t.drawn(20, 901)->x;
  test::ok(end > t.x + 3 && end < target->x - target->radius * 0.7, base::cat("it waits at its target, ", target->x - end, " m from the centre"));
  // Just fired: it is on its way to the target too.
  const Scene f;
  const auto far = f.unit(f.x + 6);
  const auto fired = f.unit(f.x);
  fired->id = 901;
  fired->kind = sim::EntityViewKind::projectile;
  fired->subtype = "basic";
  fired->targetId = 900;
  f.view(3, {fired, far});
  test::ok(f.drawn(5, 901)->x > f.x + 1, "a fresh shot flies");
}

CL_TEST("late view: a Program's shot ends at a wall, except on its way to the next unit it bounces to") {
  const Scene s(0.6, true, true);
  const auto shot = s.unit(s.x);
  shot->id = 901;
  shot->kind = sim::EntityViewKind::projectile;
  shot->subtype = "program";
  shot->vx = 24;
  shot->rangeLeft = 10;
  const auto bounced = base::make<sim::EntityView>(*shot);
  bounced->id = 902;
  bounced->targetId = 900;
  s.view(3, {shot, bounced, s.unit(s.x + 8)});
  const double end = s.drawn(20, 901)->x;
  test::ok(end > s.x + 0.3, base::cat("it goes on, ", end - s.x, " m"));
  test::ok(sim::lineClear(s.nav->grid, s.nav->grid->open, s.x, s.y, end, s.y), base::cat("not into the wall, ", end - s.x, " m"));
  test::ok(base::abs(s.drawn(20, 902)->x - s.x - 2) < 1e-9, "no wall stops a bounce");
}

CL_TEST("late view: a speed without end carries nothing away") {
  const Scene s;
  const auto shot = s.unit(s.x);
  shot->id = 901;
  shot->kind = sim::EntityViewKind::projectile;
  shot->subtype = "program";
  shot->vx = base::Infinity;
  shot->rangeLeft = 10;
  s.view(3, {shot});
  test::equal(s.drawn(8, 901)->x, s.x, "it stays where it was last seen");
}

CL_TEST("late view: when it comes, nothing jumps and 100 ms later everything is where it belongs") {
  for (const double real : {3 * STEP, 0.0, -3 * STEP}) {
    const Scene s;
    s.view(3, {s.unit(s.x)});
    s.view(6, {s.unit(s.x + 3 * STEP)});
    double last = 0;
    for (double tick = 6; tick <= 8; tick += 0.25) last = s.drawn(tick)->x;
    const double at = s.x + 3 * STEP + real;
    s.view(9, {s.unit(at)});
    s.view(12, {s.unit(at)});
    s.view(15, {s.unit(at)});
    for (double tick = 8.25; tick <= 14; tick += 0.25) {
      const double x = s.drawn(tick)->x;
      // Its own pace and that of the fading, never a jump.
      test::ok(base::abs(x - last) < 4 * STEP / 4, base::cat("a step of ", x - last, " m at ", tick));
      if (tick >= 11) test::ok(base::abs(x - at) < 1e-9, "there");
      last = x;
    }
  }
}

CL_TEST("late view: a unit that was put elsewhere is shown there at once") {
  const Scene s(12);
  s.view(3, {s.unit(s.x)});
  s.view(6, {s.unit(s.x + 3 * STEP)});
  s.drawn(6);
  s.drawn(9.5);
  s.view(9, {s.unit(s.x + 10)});
  s.view(12, {s.unit(s.x + 10)});
  test::equal(s.drawn(9.75)->x, s.x + 10);
}

CL_TEST("late view: when the clock goes back, everything is drawn where it was then") {
  const Scene s;
  s.view(3, {s.unit(s.x)});
  s.view(6, {s.unit(s.x + 3 * STEP)});
  for (double tick = 6; tick <= 12; tick += 0.5) s.drawn(tick);
  s.view(9, {s.unit(s.x + 3 * STEP)});
  for (const double tick : {5.0, 5.5, 6.0}) test::ok(base::abs(s.drawn(tick)->x - (s.x + (tick - 3) * STEP)) < 1e-9, base::cat("at ", tick));
  // The same while a difference is fading.
  s.drawn(10);
  s.view(12, {s.unit(s.x + 6 * STEP)});
  s.drawn(10.5);
  test::ok(base::abs(s.drawn(5)->x - (s.x + 2 * STEP)) < 1e-9, "in the middle of a fading");
}

CL_TEST("late view: health waits for the view, and the own Operative is left alone") {
  const Scene s;
  const auto own = [&](double at) {
    const auto e = s.unit(at);
    e->id = 1;
    return e;
  };
  s.view(3, {s.unit(s.x), own(s.x)});
  const auto hurt = s.unit(s.x + 3 * STEP);
  hurt->integrity = 77;
  s.view(6, {hurt, own(s.x + 3 * STEP)});
  test::equal(s.drawn(8)->e->integrity, 77);
  test::equal(s.drawn(8, 1)->x, s.x + 3 * STEP);
}

}  // namespace cl::client
