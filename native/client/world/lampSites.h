#pragma once

#include "base/base.h"
#include "client/world/placements.h"
#include "client/world/shopPlan.h"
#include "client/world/solidFootprints.h"

namespace cl::client {

struct LampSite : StreetVolume {
  double bottom;
  bool amber;
};
CL_FIELDS_EXTENDS(LampSite, StreetVolume, bottom, amber);

/** Mount on the closed bank behind the wall casting so poles never embed in barrier caps, dressing both far and near curbs. */
base::Array<base::Ref<LampSite>> lampSites(base::Ref<SceneryGrid> grid, base::Array<base::Ref<WorldPlacement>> walls,
                                           base::Array<base::Ref<StreetVolume>> buildings);

}  // namespace cl::client
