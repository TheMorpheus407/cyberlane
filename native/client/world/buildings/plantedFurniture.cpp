#include "client/world/buildings/plantedFurniture.h"

#include "base/inexact.h"
#include "client/world/buildings/dimensions.h"
#include "client/world/buildings/layout.h"

namespace cl::client {

static base::Array<BuildingKind> forms();

static base::Array<BuildingKind> forms() {
  static thread_local const base::Array<BuildingKind> value = {BuildingKind::planter, BuildingKind::planter_hazel, BuildingKind::planter_rain};
  return value;
}

/** The three independently grown troughs share the surveyed installation envelope.
 * Prefer the form furthest from another instance in the same row. */
void plantedFurniture(base::Array<base::Ref<BuildingPlace>> places) {
  const base::Array<base::Ref<BuildingPlace>> planted = {};
  for (const auto& place : places) {
    if (place->kind != BuildingKind::planter) continue;
    const double offset = base::mod(base::abs(base::round(place->x * 7 + place->y * 13)), forms().length());
    double clearance = -1;
    for (double i = 0; i < forms().length(); i++) {
      const BuildingKind kind = forms()[base::mod(offset + i, forms().length())];
      double nearest = base::Infinity;
      for (const auto& other : planted)
        if (other->kind == kind) {
          nearest = base::min(nearest, base::inexact::pow(place->x - other->x, 2) + base::inexact::pow(place->y - other->y, 2));
        }
      if (nearest > clearance) {
        clearance = nearest;
        place->kind = kind;
      }
    }
    planted.push(place);
  }
}

}  // namespace cl::client
