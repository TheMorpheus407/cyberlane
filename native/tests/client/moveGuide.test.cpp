#include "base/test.h"
#include "client/game/guide/moveGuideModel.h"
#include "client/game/nav.h"
#include "league/content.h"
#include "sim/systems/events.h"

namespace cl::client {

static base::Ref<MoveGuideAnchorSelf> self() {
  static thread_local const auto value = base::make<MoveGuideAnchorSelf>({.alive = true, .radius = 0.65});
  return value;
}

static base::Ref<Point> position() {
  static thread_local const auto value = base::make<Point>({.x = 10, .y = 25});
  return value;
}

CL_TEST("the hint follows the drawn Operative and clears the ground ring") {
  const auto anchor = moveGuideAnchor(self(), position(), true);
  test::ok(anchor);
  test::equal(anchor->x, position()->x);
  test::ok(anchor->y > position()->y + self()->radius);
}

CL_TEST("the hint needs an open field and a live Operative") {
  test::equal(moveGuideAnchor(self(), position(), false), base::none);
  const auto dead = base::make<MoveGuideAnchorSelf>(*self());
  dead->alive = false;
  test::equal(moveGuideAnchor(dead, position(), true), base::none);
}

static base::Array<double> route() {
  static thread_local const base::Array<double> value = {12, 25.2, 13.004, 25};
  return value;
}

static base::Ref<MoveViewSelf> walking() {
  static thread_local const auto value = base::make<MoveViewSelf>(
      {.alive = true, .attackMove = base::none, .order = sim::SelfViewOrder::move, .route = {13, 25}, .x = 10.5, .y = position()->y});
  return value;
}

static base::Ref<MoveView> view() {
  static thread_local const auto value = base::make<MoveView>({.tick = 126, .events = {}, .self = walking()});
  return value;
}

CL_TEST("the guide waits for a server step on the acknowledged route") {
  const auto guide = base::create<MoveGuideModel>();
  guide->ordered(4, route());
  test::equal(guide->observe(position(), view()), false);
  guide->ack(4, 123, 1);
  const auto acknowledged = base::make<MoveView>(*view());
  acknowledged->tick = 123;
  test::equal(guide->observe(position(), acknowledged), false);
  const auto stationary = base::make<MoveView>(*view());
  stationary->self = base::make<MoveViewSelf>(*walking());
  stationary->self->x = position()->x;
  stationary->self->y = position()->y;
  test::equal(guide->observe(position(), stationary), false);
  test::equal(guide->observe(position(), view()), true);
}

CL_TEST("even a walk that finishes between views completes the guide") {
  const auto guide = base::create<MoveGuideModel>();
  guide->ordered(4, {10.2, 25});
  guide->ack(4, 123, 1);
  const auto finished = base::make<MoveView>(*view());
  finished->self = base::make<MoveViewSelf>(*walking());
  finished->self->x = 10.2;
  finished->self->order = sim::SelfViewOrder::none;
  finished->self->route = {};
  test::equal(guide->observe(position(), finished), true);
}

CL_TEST("a different order or a server refusal cannot complete the guide") {
  const auto guide = base::create<MoveGuideModel>();
  test::equal(guide->observe(position(), view()), false);
  guide->ordered(4, route());
  guide->ack(4, 123, 1);
  const auto different = base::make<MoveView>(*view());
  different->self = base::make<MoveViewSelf>(*walking());
  different->self->route = {20, 25};
  test::equal(guide->observe(position(), different), false);
  test::equal(guide->observe(position(), view()), false);

  guide->ordered(5, route());
  guide->ack(5, 123, 2);
  const auto refusal =
      base::make<sim::ViewEventRejected>({.type = sim::ViewEventTag::rejected, .tick = 123, .seq = 2, .command = "move", .reason = "unreachable"});
  const auto rejected = base::make<MoveView>(*view());
  rejected->events = {refusal};
  test::equal(guide->observe(position(), rejected), false);
  test::equal(guide->observe(position(), view()), false);
}

CL_TEST("an acknowledged click that stays at the same point leaves the guide incomplete") {
  const auto guide = base::create<MoveGuideModel>();
  guide->ordered(4, {position()->x, position()->y});
  guide->ack(4, 123, 1);
  const auto stationary = base::make<MoveView>(*view());
  stationary->self = base::make<MoveViewSelf>(*walking());
  stationary->self->x = position()->x;
  stationary->self->y = position()->y;
  stationary->self->order = sim::SelfViewOrder::none;
  stationary->self->route = {};
  test::equal(guide->observe(position(), stationary), false);
}

// ---- The marker of a move order (nav.h moveEnd), on the routes the District gives.

static base::Ref<Nav> district() {
  static thread_local const auto content = league::loadContent("district", "4v4");
  static thread_local const auto value = base::create<Nav>(content->map, content->balance, sim::TeamName::A);
  return value;
}

/** The marker of a click at (x, y), given as Match::orderMove gives the order. */
static base::Ref<MoveEnd> markerOf(double fromX, double fromY, double x, double y) {
  const auto p = district()->reachable(fromX, fromY, x, y);
  test::ok(p, "the server will route there");
  const auto route = district()->path(fromX, fromY, p->x, p->y);
  test::ok(route, "and gives a route");
  const auto end = moveEnd(fromX, fromY, x, y, *route);
  if (!end->refused) {
    test::equal(end->x, (*route)[route->length() - 2], "the marker is the route's last point");
    test::equal(end->y, (*route)[route->length() - 1]);
  }
  return end;
}

CL_TEST("a click on walkable ground is marked where it was made") {
  const auto end = markerOf(39.75, 84.25, 36.25, 84.25);
  test::equal(end->refused, false);
  test::equal(end->x, 36.25);
  test::equal(end->y, 84.25);
}

CL_TEST("a click that leads back to where the Operative stands is refused, at the click") {
  // The District beside the lane: the nearest ground to the click is the Operative's own.
  const auto end = markerOf(39.75, 84.25, 45.7, 87.2);
  test::equal(end->refused, true);
  test::equal(end->x, 45.7);
  test::equal(end->y, 87.2);
}

CL_TEST("a click into a wall is marked where the walk ends") {
  // The same click from farther away: the walk to that ground is worth it.
  const auto end = markerOf(36.25, 84.25, 45.7, 87.2);
  test::equal(end->refused, false);
  test::ok(end->x != 45.7 || end->y != 87.2, "not under the pointer");
}

CL_TEST("a short step on open ground is no refusal") {
  const auto end = moveEnd(10, 10, 10.4, 10, {10.4, 10});
  test::equal(end->refused, false);
  test::equal(end->x, 10.4);
}

}  // namespace cl::client
