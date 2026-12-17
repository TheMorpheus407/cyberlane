#pragma once

#include "base/base.h"
#include "sim/systems/events.h"

namespace cl::client {

using LastHit = sim::ViewEventLastHit;

struct ScreenPoint {
  double x;
  double y;
  bool visible;
};
CL_FIELDS(ScreenPoint, x, y, visible);

inline constexpr double LAST_HIT_CREDIT_HEIGHT = 1.35;

base::Null<double> droneLastHitReward(base::Ref<LastHit> event);

CL_ENUM(LastHitCreditDestinationResult, world, balance);
LastHitCreditDestinationResult lastHitCreditDestination(base::Null<base::Ref<ScreenPoint>> point, double width, double height);

}  // namespace cl::client
