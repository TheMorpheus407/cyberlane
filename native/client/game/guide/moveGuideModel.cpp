#include "client/game/guide/moveGuideModel.h"

#include "base/inexact.h"

namespace cl::client {

static bool sameGoal(base::Ref<Point> goal, double x, double y);

static bool sameGoal(base::Ref<Point> goal, double x, double y) {
  // The server rounds coordinates to hundredths before sending them.
  return base::abs(goal->x - x) <= 0.01 && base::abs(goal->y - y) <= 0.01;
}

bool MoveGuideModel::walked(base::Opt<base::Ref<WalkedPrevious>> previous, base::Ref<MoveViewSelf> self) {
  if (!previous || !previous->alive || !self->alive) return false;
  const double distance = base::inexact::hypot(self->x - previous->x, self->y - previous->y);
  return distance > 0.035 && distance < 2.8 &&
         (self->route.length() > 0 || self->order == sim::SelfViewOrder::move || self->attackMove != base::none);
}

void MoveGuideModel::ordered(double n, base::Array<double> route) {
  if (route.length() < 2) return;
  // Use the path endpoint because a click near a wall can snap to a different point.
  pending = base::make<MoveGuideModelPending>({.n = n, .goal = base::make<Point>({.x = route[route.length() - 2], .y = route[route.length() - 1]})});
}

void MoveGuideModel::ack(double n, double applies, double seq) {
  if (!pending || pending->n != n) return;
  acknowledged = base::make<MoveGuideModelAcknowledged>({.goal = pending->goal, .applies = applies, .seq = seq});
  pending = base::none;
}

bool MoveGuideModel::observe(base::Opt<base::Ref<Point>> previous, base::Ref<MoveView> view) {
  const base::Ref<MoveViewSelf> self = view->self;
  const double tick = view->tick;
  const base::Array<sim::ViewEvent> events = view->events;
  const auto move = acknowledged;
  if (!move || tick <= move->applies) return false;

  const base::Array<double> route = self->route;
  // A short walk can finish before the next view and leave an empty route.
  const bool followsClick = self->alive && self->attackMove == base::none &&
                            (route.length() > 0 ? self->order == sim::SelfViewOrder::move &&
                                                      sameGoal(move->goal, route.get(route.length() - 2).orElse(base::NaN), route[route.length() - 1])
                                                : self->order != sim::SelfViewOrder::attack && sameGoal(move->goal, self->x, self->y));
  if (!followsClick || events.some([&](sim::ViewEvent e) {
        const auto eRejected = e.tryAs<sim::ViewEventRejected>();
        return eRejected && eRejected->seq == move->seq;
      })) {
    acknowledged = base::none;
    return false;
  }
  if (route.length() == 0) acknowledged = base::none;
  return previous != base::none && (self->x != previous->x || self->y != previous->y);
}

base::Null<base::Ref<Point>> moveGuideAnchor(base::Ref<MoveGuideAnchorSelf> self, base::Ref<Point> position, bool fieldOpen) {
  if (!fieldOpen || !self->alive) return base::none;
  // Anchor beyond the front of the selection ring so zooming leaves the figure clear.
  return base::make<Point>({.x = position->x, .y = position->y + self->radius + 0.5});
}

}  // namespace cl::client
