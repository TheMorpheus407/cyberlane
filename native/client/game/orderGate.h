// Which views may steer the predicted Operative. The prediction runs an own order in the frame it is given; the
// views keep showing the Operative under its earlier order until that command took effect on the server, a
// window later and under lag much later. Anything that follows the server's order (a target the Operative took by
// itself on guard or in an attack-move) must wait for a view from after that moment, or the figure turns back to a target the player has just
// left. Pure.

#pragma once

#include <string>

#include "base/base.h"

namespace cl::client {

CL_ENUM(FollowStepTag, attack, move, stand);

struct FollowStepAttack {
  FollowStepTag kind = FollowStepTag::attack;
  double target;
};
CL_FIELDS(FollowStepAttack, kind, target);
CL_TAG(FollowStepAttack, kind);

struct FollowStepMove {
  FollowStepTag kind = FollowStepTag::move;
  double x;
  double y;
};
CL_FIELDS(FollowStepMove, kind, x, y);
CL_TAG(FollowStepMove, kind);

struct FollowStepStand {
  FollowStepTag kind = FollowStepTag::stand;
};
CL_FIELDS(FollowStepStand, kind);
CL_TAG(FollowStepStand, kind);

using FollowStep = base::Null<base::Union<FollowStepAttack, FollowStepMove, FollowStepStand>>;

CL_ENUM(OwnOrderViewOrder, none, move, attack);

struct OwnOrderViewAttackMove {
  double x;
  double y;
};
CL_FIELDS(OwnOrderViewAttackMove, x, y);

struct OwnOrderView {
  bool alive;
  OwnOrderViewOrder order;
  base::Null<double> targetId;
  base::Null<base::Ref<OwnOrderViewAttackMove>> attackMove;
};
CL_FIELDS(OwnOrderView, alive, order, targetId, attackMove);

class OrderGate;

struct FollowAttackMovePredicted {
  std::string mode;
  base::Null<double> target;
};
CL_FIELDS(FollowAttackMovePredicted, mode, target);

/**
 * What the prediction takes over from the server's Operative where the core chooses for it: the target it took by
 * itself (standing guard, sim systems/orders.ts, or an attack-move), the walk on to an attack-move's point after
 * that target fell, and the standing still when the core let a target go that the prediction still attacks. Null
 * when there is nothing to take over, and always null for a view that does not show the latest own order yet.
 */
FollowStep followAttackMove(base::Ref<OwnOrderView> self, double tick, double est, base::Ref<OrderGate> gate,
                            base::Ref<FollowAttackMovePredicted> predicted);

class OrderGate {
 private:
  double n = -1;
  double sentAt = 0;
  base::Null<double> applies = base::none;

 public:
  /** An own command that changes or ends the standing order went out (or is held to go out) at tick `est`. */
  void ordered(double n, double est);

  /** The server put command `n` into the window that takes effect at tick `applies`. */
  void ack(double n, double applies);

  /** Command `n` never takes effect: the views count again as they are. */
  void forget(double n);

  /** True if a view of tick `tick` shows the Operative under the latest own order. */
  bool current(double tick, double est);
};

}  // namespace cl::client
