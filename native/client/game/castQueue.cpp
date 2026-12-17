// The queued cast: a targeted Program cast on a unit beyond its range makes the Operative walk towards the unit
// and casts as soon as it is in range. The core has no such order (it refuses the cast as out of range), so this
// is the client's own, and scripts have to do the same themselves.
//
// It ends when the player gives an order of their own (move, stop, attack, attack-move, another cast, Esc), when
// the unit leaves sight or dies (with a message), when the Operative goes offline, and when the Program can no
// longer be cast for a reason walking does not cure (no charge, not enough Bandwidth). A cast the core still finds
// out of range (the unit walked on in the meantime) is queued again, at most twice.
//
// Pure: the game hands in what it sees each frame and carries out the step this returns.
#include "client/game/castQueue.h"

#include "base/inexact.h"
#include "client/game/castAim.h"
#include "client/programs/model.h"

namespace cl::client {

static base::Set<std::string> WAITABLE();

/** Ticks between two new routes towards a moving unit (as the core's chase, systems/orders.ts). */
constexpr double REPLAN_TICKS = 6;
constexpr double REPLAN_DISTANCE = 0.75;
/** Reasons that walking does not cure: the queued cast ends with them. */
static base::Set<std::string> WAITABLE() {
  static thread_local const base::Set<std::string> value = {"outOfRange", "busy", "disabled", "rooted"};
  return value;
}

base::Ref<QueuedCast> CastQueue::queue(double slot, base::Ref<ProgramInfo> info, double target, double stamp) {
  current = base::make<QueuedCast>({.slot = slot,
                                    .info = info,
                                    .target = target,
                                    .stamp = stamp,
                                    .goalX = base::NaN,
                                    .goalY = base::NaN,
                                    .nextPlan = -base::Infinity,
                                    .retries = 0});
  return *current;
}

/** The player gave an order of their own. */
void CastQueue::cancel() {
  current = base::none;
}

/**
 * A cast that came from the queue was refused as out of range: queued again (at most twice) if the player has
 * given no order since. Returns true if it was.
 */
bool CastQueue::requeue(base::Ref<QueuedCast> q, double stamp) {
  if (q->retries >= 2 || q->stamp != stamp || current != base::none) return false;
  const auto copy = base::make<QueuedCast>(*q);
  copy->retries = q->retries + 1;
  copy->nextPlan = -base::Infinity;
  copy->goalX = base::NaN;
  copy->goalY = base::NaN;
  current = copy;
  return true;
}

/** One frame: what to do now. */
QueueStep CastQueue::step(base::Ref<QueueView> v) {
  const auto q = current;
  if (!q) return base::make<QueueStepIdle>({});
  if (!v->alive) {
    current = base::none;
    return base::make<QueueStepCancel>({.reason = base::none});
  }
  if (!v->target) {
    current = base::none;
    return base::make<QueueStepCancel>({.reason = base::cat(q->info->name, ": ", v->died ? "target gone" : "target out of sight")});
  }
  // Where the unit will be when the cast reaches the core: a unit that walks is taken that far along its way.
  const double ahead = (v->aheadTicks * v->target->moveSpeed) / v->tickRate;
  const double tx = v->target->x + v->target->dx * ahead;
  const double ty = v->target->y + v->target->dy * ahead;
  const auto reason = v->check(tx, ty);
  const double dist = base::inexact::hypot(tx - v->sx, ty - v->sy);
  if (reason == base::none && dist <= v->castRange + v->target->radius - QUEUE_MARGIN) {
    current = base::none;
    return base::make<QueueStepCast>({.x = tx, .y = ty, .queued = *q});
  }
  if (reason != base::none && !WAITABLE().has(*reason)) {
    current = base::none;
    return base::make<QueueStepCancel>({.reason = base::cat(q->info->name, ": ", CAST_REASON_TEXT().get(*reason).orElse(*reason))});
  }
  if (v->est >= q->nextPlan && !(base::inexact::hypot(tx - q->goalX, ty - q->goalY) < REPLAN_DISTANCE)) {
    q->nextPlan = v->est + REPLAN_TICKS;
    q->goalX = tx;
    q->goalY = ty;
    return base::make<QueueStepMove>({.x = tx, .y = ty});
  }
  return base::make<QueueStepWait>({});
}

}  // namespace cl::client
