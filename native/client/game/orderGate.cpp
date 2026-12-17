// Which views may steer the predicted Operative. The prediction runs an own order in the frame it is given; the
// views keep showing the Operative under its earlier order until that command took effect on the server, a
// window later and under lag much later. Anything that follows the server's order (an attack-move's choice of
// target) must wait for a view from after that moment, or the figure turns back to a target the player has just
// left. Pure.

#include "client/game/orderGate.h"

namespace cl::client {

/**
 * What the prediction takes over from the server's Operative during an attack-move, whose targets the core
 * chooses: the target it took, or the walk on to the point after that target fell. Null when there is nothing
 * to take over, and always null for a view that does not show the latest own order yet.
 */
FollowStep followAttackMove(base::Ref<OwnOrderView> self, double tick, double est, base::Ref<OrderGate> gate,
                            base::Ref<FollowAttackMovePredicted> predicted) {
  if (!self->alive || !gate->current(tick, est)) return base::none;
  if (self->order == OwnOrderViewOrder::attack && self->targetId != base::none &&
      (predicted->mode != "attack" || predicted->target != self->targetId))
    return base::make<FollowStepAttack>({.kind = FollowStepTag::attack, .target = *self->targetId});
  if (self->attackMove != base::none && self->order == OwnOrderViewOrder::move && predicted->mode != "move")
    return base::make<FollowStepMove>({.kind = FollowStepTag::move, .x = self->attackMove->x, .y = self->attackMove->y});
  if (self->order == OwnOrderViewOrder::none && predicted->mode == "attack") return base::make<FollowStepStand>({.kind = FollowStepTag::stand});
  return base::none;
}

/** An acknowledgement that has not come after this many ticks no longer holds the views back. */
constexpr double ACK_TIMEOUT_TICKS = 45;

/** An own command that changes or ends the standing order went out (or is held to go out) at tick `est`. */
void OrderGate::ordered(double n, double est) {
  this->n = n;
  this->sentAt = est;
  this->applies = base::none;
}

/** The server put command `n` into the window that takes effect at tick `applies`. */
void OrderGate::ack(double n, double applies) {
  if (n == this->n) this->applies = applies;
}

/** Command `n` never takes effect: the views count again as they are. */
void OrderGate::forget(double n) {
  if (n == this->n) this->n = -1;
}

/** True if a view of tick `tick` shows the Operative under the latest own order. */
bool OrderGate::current(double tick, double est) {
  if (this->n < 0) return true;
  if (this->applies == base::none) return est - this->sentAt > ACK_TIMEOUT_TICKS;
  return tick > *this->applies;
}

}  // namespace cl::client
