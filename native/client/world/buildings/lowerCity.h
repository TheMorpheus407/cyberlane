#pragma once

#include "base/base.h"
#include "client/world/buildings/layout.h"

namespace cl::client {

struct CityLevels {
  double deck;
  double gallery;
  double street;
  double galleryDepth;
};
CL_FIELDS(CityLevels, deck, gallery, street, galleryDepth);

/**
 * The gallery has its own pavement halfway down the retaining wall. The deck is the bank's top, where every building,
 * lamp and bench of the upper city stands (they are placed at the kit roof's height).
 */
base::Ref<CityLevels> cityLevels();

struct LowerCityPlacesMap {
  double width;
  double height;
};
CL_FIELDS(LowerCityPlacesMap, width, height);

base::Array<base::Ref<BuildingPlace>> lowerCityPlaces(base::Ref<LowerCityPlacesMap> map, base::Array<base::Ref<BuildingPlace>> upperStreet = {});

}  // namespace cl::client
