// What the world view places on the bank besides the kit's own plan: the buildings and furniture of the upper city,
// the lower city, the quay lanterns, the street pieces of streetSigns.ts, and the bodies that need a foundation.
// Shared by worldView.ts and the ground audit, so the audit measures exactly what is drawn.
#pragma once

#include "base/base.h"
#include "base/inexact.h"
#include "client/world/buildings/layout.h"
#include "client/world/fields.h"
#include "client/world/lampSites.h"
#include "client/world/placements.h"
#include "client/world/shopPlan.h"
#include "client/world/worldPlan.h"
#include "sim/content/data.h"

namespace cl::client {

struct StreetDressingFooted : StreetVolume {
  double bottom;
};
CL_FIELDS_EXTENDS(StreetDressingFooted, StreetVolume, bottom);

struct StreetDressing {
  base::Array<base::Ref<BuildingPlace>> streetscape;
  base::Array<base::Ref<BuildingPlace>> lowerCity;
  base::Array<base::Ref<LampSite>> lanterns;
  base::Array<base::Ref<WorldPlacement>> signs;
  /** Everything of the upper city that stands on a retaining foundation where it has no deck under it. */
  base::Array<base::Ref<StreetDressingFooted>> footed;
};
CL_FIELDS(StreetDressing, streetscape, lowerCity, lanterns, signs, footed);

/**
 * A house or a bench shows its front (local +Z) to the street it stands at. One laid out with its back to the nearer
 * walkable ground (a metre behind it, more than half a metre nearer than what lies before its front) is turned
 * round on its plot: the footprint stays, the face changes sides.
 */
template <typename T>
base::Ref<T> facingTheStreet(base::Ref<sim::MapData> map, base::Ref<T> b) {
  const double ahead = b->depth / 2 + 1, fx = base::inexact::sin(b->yaw), fy = base::inexact::cos(b->yaw);
  const double front = exactDistance(map, b->x + fx * ahead, b->y + fy * ahead);
  const double back = exactDistance(map, b->x - fx * ahead, b->y - fy * ahead);
  if (front > back + 0.5 && back < 1.5) {
    const auto copy = base::make<T>(*b);
    copy->yaw = b->yaw + base::inexact::PI;
    return copy;
  }
  return b;
}

base::Ref<StreetDressing> streetDressing(base::Ref<sim::MapData> map, base::Ref<WorldPlan> plan, base::Record<base::Ref<KitDims>> kit);

}  // namespace cl::client
