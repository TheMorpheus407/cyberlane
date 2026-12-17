#pragma once

#include "base/base.h"
#include "client/world/fields.h"

namespace cl::client {

/** Closed loops of the field's zero line (marching squares with linear interpolation, saddles split). */
base::Array<base::Array<double>> traceLoops(base::Ref<Field> f);

/** Douglas-Peucker on a closed loop; keeps the two points farthest apart and every point off the line by > tol. */
base::Array<double> simplifyLoop(base::Array<double> loop, double tol);

}  // namespace cl::client
