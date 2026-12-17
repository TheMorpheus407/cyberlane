#pragma once

#include "base/base.h"

namespace cl::client {

/** Radius of the Relay's feet, including the off-axis corners missed by its bounding box width. */
inline constexpr double relayFootRadius = 1.506;

/** The millimetre covers rounding in the model table. Smaller bodies keep their authored silhouette. */
double fitStructureFootprint(double authoredRadius, double collisionRadius);

}  // namespace cl::client
