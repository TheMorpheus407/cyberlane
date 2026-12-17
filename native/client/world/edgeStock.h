#pragma once

#include <string>

#include "base/base.h"
#include "client/world/fields.h"
#include "client/world/placements.h"

namespace cl::client {

bool isWallRun(base::Ref<WorldPlacement> p);

/** The shoulders of the castings project beyond their foot. Seat the toe on a low course inside the surveyed box. */
base::Ref<WorldPlacement> wallSill(base::Ref<WorldPlacement> p, base::Ref<KitDims> wall, base::Ref<KitDims> curb);

/** Major frontage changes at block boundaries. Base overlooks and north-facing lane shopfronts use open railings; camp pits, objective arenas, and south banks retain solid dark armored walls so exterior light stays occluded. */
std::string edgeStock(double x, double y, double length, base::Null<FloorKind> kind, bool big, double ny = 0);

}  // namespace cl::client
