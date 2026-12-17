#pragma once

#include "base/base.h"
#include "client/programs/model.h"
#include "sim/systems/events.h"

namespace cl::client {

struct Body {
  double x;
  double y;
  double radius;
};
CL_FIELDS(Body, x, y, radius);

struct Due {
  double tick;
  sim::ViewEvent ev;
  base::Opt<double> dashDeadline = base::none;
  /** The queue item whose contact interrupts this one: the item itself, whose tick may still move. */
  base::Opt<base::Ref<Due>> interruptContact = base::none;
};
CL_FIELDS(Due, tick, ev, dashDeadline, interruptContact);

// Direct targeted damage has no server projectile. All other deliveries already have a carrier.
bool directStrike(base::Opt<base::Null<base::Ref<ProgramInfo>>> info);

// Late-tick projectile damage can precede the core's channel check by one tick.
template <class T>
base::Opt<base::Ref<T>> interruptingContact(base::Array<base::Ref<T>> queue, double self, double cut) {
  base::Opt<base::Ref<T>> first = base::none;
  for (const auto& contact : queue) {
    const sim::ViewEvent ev = contact->ev;
    if (const auto evDamage = ev.tryAs<sim::ViewEventDamage>()) {
      if (evDamage->target == self && evDamage->tick >= cut - 1 && evDamage->tick <= cut && (!first || contact->tick < first->tick)) first = contact;
    }
  }
  return first;
}

/** A moving target or interpolation boundary can leave the dash a frame short of the projected edge. */
void waitForDashContact(base::Array<base::Ref<Due>> queue, double tick, base::Map<double, base::Ref<Body>> bodies);

double dashTravel(base::Opt<base::Null<base::Ref<ProgramInfo>>> info, base::Ref<Body> source, base::Ref<Body> victim);

struct PendingDamageQueue {
  double tick;
  sim::ViewEvent ev;
};
CL_FIELDS(PendingDamageQueue, tick, ev);

double pendingDamage(base::Array<base::Ref<PendingDamageQueue>> queue, double target, double tick);

}  // namespace cl::client
