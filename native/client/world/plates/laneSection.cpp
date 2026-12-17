#include "client/world/plates/laneSection.h"

#include "base/inexact.h"

namespace cl::client {

base::Null<base::Ref<LaneSectionResult>> laneSection(base::Ref<sim::MapLane> lane, double x) {
  for (double i = 1; i < lane->waypoints.length(); i++) {
    const auto a = lane->waypoints[i - 1], b = lane->waypoints[i];
    const double dx = b->x - a->x;
    if (dx == 0 || x < base::min(a->x, b->x) || x > base::max(a->x, b->x)) continue;
    return base::make<LaneSectionResult>({
        .z = a->y + (b->y - a->y) * (x - a->x) / dx,
        .yaw = -base::inexact::atan2(b->y - a->y, dx),
    });
  }
  return base::none;
}

}  // namespace cl::client
