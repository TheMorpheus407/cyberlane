// Point of packages/client/src/game/pointer.ts: the part of that file that is plain logic,
// lifted out for the port by port/client/lift.ts (port/client/decisions.tsv). Generated; the browser client does not import it.
#pragma once

#include "base/base.h"

namespace cl::client {

struct Point {
  double x;
  double y;
};
CL_FIELDS(Point, x, y);

}  // namespace cl::client
