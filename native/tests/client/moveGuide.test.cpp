#include "base/test.h"
#include "client/game/guide/moveGuideModel.h"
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

}  // namespace cl::client
