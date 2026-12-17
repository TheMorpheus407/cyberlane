#pragma once

#include "base/base.h"
#include "client/game/point.h"
#include "sim/view/types.h"

namespace cl::client {

struct MoveViewSelf {
  bool alive;
  base::Null<base::Ref<sim::SelfViewAttackMove>> attackMove;
  sim::SelfViewOrder order;
  base::Array<double> route;
  double x;
  double y;
};
CL_FIELDS(MoveViewSelf, alive, attackMove, order, route, x, y);

struct MoveView {
  double tick;
  decltype(sim::PlayerView::events) events;
  base::Ref<MoveViewSelf> self;
};
CL_FIELDS(MoveView, tick, events, self);

struct MoveGuideModelPending {
  double n;
  base::Ref<Point> goal;
};
CL_FIELDS(MoveGuideModelPending, n, goal);

struct MoveGuideModelAcknowledged {
  base::Ref<Point> goal;
  double applies;
  double seq;
};
CL_FIELDS(MoveGuideModelAcknowledged, goal, applies, seq);

struct WalkedPrevious : Point {
  bool alive;
};
CL_FIELDS_EXTENDS(WalkedPrevious, Point, alive);

class MoveGuideModel {
 private:
  base::Null<base::Ref<MoveGuideModelPending>> pending = base::none;
  base::Null<base::Ref<MoveGuideModelAcknowledged>> acknowledged = base::none;

 public:
  bool walked(base::Opt<base::Ref<WalkedPrevious>> previous, base::Ref<MoveViewSelf> self);
  void ordered(double n, base::Array<double> route);
  void ack(double n, double applies, double seq);
  bool observe(base::Opt<base::Ref<Point>> previous, base::Ref<MoveView> view);
};

struct MoveGuideAnchorSelf {
  bool alive;
  double radius;
};
CL_FIELDS(MoveGuideAnchorSelf, alive, radius);

base::Null<base::Ref<Point>> moveGuideAnchor(base::Ref<MoveGuideAnchorSelf> self, base::Ref<Point> position, bool fieldOpen);

}  // namespace cl::client
