#pragma once

#include "base/base.h"
#include "client/world/buildings/layout.h"

namespace cl::client {

/** The three independently grown troughs share the surveyed installation envelope.
 * Prefer the form furthest from another instance in the same row. */
void plantedFurniture(base::Array<base::Ref<BuildingPlace>> places);

}  // namespace cl::client
