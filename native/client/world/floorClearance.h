#pragma once

#include "base/base.h"
#include "client/game/point.h"

namespace cl::client {

struct Bed : Point {
  double w;
  double h;
};
CL_FIELDS_EXTENDS(Bed, Point, w, h);

/** Circular clearance also covers a drain or a rotated legend. */
bool clearOfBeds(base::Ref<Point> point, double margin, base::Array<base::Ref<Bed>> beds);

}  // namespace cl::client
