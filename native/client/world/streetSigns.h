#pragma once

#include "base/base.h"
#include "client/world/buildings/layout.h"
#include "client/world/lampSites.h"
#include "client/world/placements.h"
#include "sim/content/data.h"

namespace cl::client {

/**
 * Place illuminated base SHOP bays, layered cyberpunk skyline towers beyond each base railing,
 * glowing neon brand signs at match-camera sightline height, and warm curb bollard lanterns across
 * both District and Backstreet (lanes, alleys, camp entries, and base terraces).
 * Every part is strictly verified against the core's walkable navigation grid and kept clear of
 * neighbouring lanterns, benches, planters, booths, and barrier walls so no two props collide or clip.
 */
base::Array<base::Ref<WorldPlacement>> streetSignPlacements(base::Ref<sim::MapData> map, base::Record<base::Ref<KitDims>> kit,
                                                            base::Array<base::Ref<BuildingPlace>> buildings,
                                                            base::Array<base::Ref<BuildingPlace>> lowerCity,
                                                            base::Array<base::Ref<LampSite>> lanterns = {},
                                                            base::Array<base::Ref<WorldPlacement>> walls = {});

}  // namespace cl::client
