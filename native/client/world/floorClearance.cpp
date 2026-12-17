#include "client/world/floorClearance.h"

#include "base/inexact.h"

namespace cl::client {

/** Circular clearance also covers a drain or a rotated legend. */
bool clearOfBeds(base::Ref<Point> point, double margin, base::Array<base::Ref<Bed>> beds) {
  return beds.every([&](base::Ref<Bed> b) {
    return base::inexact::hypot(base::max(0, base::abs(point->x - b->x) - b->w / 2), base::max(0, base::abs(point->y - b->y) - b->h / 2)) > margin;
  });
}

}  // namespace cl::client
