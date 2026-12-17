#pragma once

#include <string>

#include "base/base.h"
#include "client/world/buildings/layout.h"
#include "client/world/placements.h"
#include "client/world/shopPlan.h"
#include "client/world/solidFootprints.h"
#include "client/world/worldPlan.h"
#include "sim/content/data.h"

namespace cl::client {

CL_ENUM(CrossingLayer, open, nav);

struct Crossing : StreetVolume {
  std::string kind;
  CrossingLayer layer;
  base::Array<double> cells;
};
CL_FIELDS_EXTENDS(Crossing, StreetVolume, kind, layer, cells);

struct SurveySolidsResult {
  double buildingsAndFurniture;
  double lowerCity;
  double testedFreeStanding;
  double testedContourParts;
  base::Array<base::Ref<Crossing>> crossings;
};
CL_FIELDS(SurveySolidsResult, buildingsAndFurniture, lowerCity, testedFreeStanding, testedContourParts, crossings);

base::Ref<SurveySolidsResult> surveySolids(base::Ref<SceneryGrid> grid, base::Ref<WorldPlan> plan, base::Record<base::Ref<KitDims>> kit,
                                           base::Array<base::Ref<BuildingPlace>> places, base::Array<base::Ref<BuildingPlace>> lowerCity,
                                           base::Opt<base::Ref<sim::MapData>> map = base::none);

}  // namespace cl::client
