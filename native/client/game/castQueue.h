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
#pragma once

#include <string>

#include "base/base.h"
#include "client/programs/model.h"

namespace cl::client {

struct QueuedCast {
  double slot;
  base::Ref<ProgramInfo> info;
  /** Handle of the unit. */
  double target;
  /** The player's order count when it was queued: any later order of the player's own ends it. */
  double stamp;
  /** Where the last move order went, and the tick before which no new route is planned. */
  double goalX;
  double goalY;
  double nextPlan;
  /** Casts the core refused as out of range that were queued again. */
  double retries;
};
CL_FIELDS(QueuedCast, slot, info, target, stamp, goalX, goalY, nextPlan, retries);

struct QueueViewTarget {
  double x;
  double y;
  double radius;
  double dx;
  double dy;
  double moveSpeed;
};
CL_FIELDS(QueueViewTarget, x, y, radius, dx, dy, moveSpeed);

struct QueueView {
  /** Estimated server tick of the present. */
  double est;
  bool alive;
  /** The own Operative (the prediction). */
  double sx;
  double sy;
  /** The unit as drawn, with its direction of travel (unit vector or 0) and speed; null if it is not in sight. */
  base::Null<base::Ref<QueueViewTarget>> target;
  /** The views reported the unit's death. */
  bool died;
  /** Cast range of the stage that would be cast (centre to edge). */
  double castRange;
  /** Ticks between the drawn picture of the unit and the cast reaching the core (render delay plus one window). */
  double aheadTicks;
  double tickRate;
  /** Why the cast could not go out at that point now, as the quick-cast check says (null: it could). */
  base::Fn<base::Null<std::string>(double tx, double ty)> check;
};
CL_FIELDS(QueueView, est, alive, sx, sy, target, died, castRange, aheadTicks, tickRate, check);

CL_ENUM(QueueStepTag, idle, wait, move, cast, cancel);

struct QueueStepIdle {
  QueueStepTag kind = QueueStepTag::idle;
};
CL_FIELDS(QueueStepIdle, kind);
CL_TAG(QueueStepIdle, kind);

struct QueueStepWait {
  QueueStepTag kind = QueueStepTag::wait;
};
CL_FIELDS(QueueStepWait, kind);
CL_TAG(QueueStepWait, kind);

struct QueueStepMove {
  QueueStepTag kind = QueueStepTag::move;
  double x;
  double y;
};
CL_FIELDS(QueueStepMove, kind, x, y);
CL_TAG(QueueStepMove, kind);

/** Cast now at the unit (the point is where the unit is expected when the cast applies). */
struct QueueStepCast {
  QueueStepTag kind = QueueStepTag::cast;
  double x;
  double y;
  base::Ref<QueuedCast> queued;
};
CL_FIELDS(QueueStepCast, kind, x, y, queued);
CL_TAG(QueueStepCast, kind);

struct QueueStepCancel {
  QueueStepTag kind = QueueStepTag::cancel;
  base::Null<std::string> reason;
};
CL_FIELDS(QueueStepCancel, kind, reason);
CL_TAG(QueueStepCancel, kind);

using QueueStep = base::Union<QueueStepIdle, QueueStepWait, QueueStepMove, QueueStepCast, QueueStepCancel>;

/** A queued cast goes out this far inside the cast range (the server checks with its own positions). */
inline constexpr double QUEUE_MARGIN = 0.25;

class CastQueue {
 public:
  base::Null<base::Ref<QueuedCast>> current = base::none;

  base::Ref<QueuedCast> queue(double slot, base::Ref<ProgramInfo> info, double target, double stamp);

  /** The player gave an order of their own. */
  void cancel();

  /**
   * A cast that came from the queue was refused as out of range: queued again (at most twice) if the player has
   * given no order since. Returns true if it was.
   */
  bool requeue(base::Ref<QueuedCast> q, double stamp);

  /** One frame: what to do now. */
  QueueStep step(base::Ref<QueueView> v);
};

}  // namespace cl::client
