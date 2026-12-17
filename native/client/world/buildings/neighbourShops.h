#pragma once

#include "base/base.h"
#include "client/world/buildings/layout.h"

namespace cl::client {

/** A landmark keeps its address. Interchangeable infill lots can use a different native frontage. */
void neighbourShops(base::Array<base::Ref<BuildingPlace>> places, base::Array<base::Ref<BuildingPlace>> infill);

}  // namespace cl::client
