#include "client/world/structureFootprint.h"

namespace cl::client {

/** The millimetre covers rounding in the model table. Smaller bodies keep their authored silhouette. */
double fitStructureFootprint(double authoredRadius, double collisionRadius) {
  return base::min(1, collisionRadius / (authoredRadius + 0.001));
}

}  // namespace cl::client
