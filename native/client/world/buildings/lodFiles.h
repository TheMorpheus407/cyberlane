#pragma once

#include <string>

#include "base/base.h"
#include "client/game/render/quality.h"

namespace cl::client {

/** Benches, planters and parked vans: street furniture, not architecture. */
bool isStreetFurniture(std::string kind);

CL_ENUM(BuildingFilesResultTag, furniture, buildings);

struct BuildingFilesResultFurniture {
  BuildingFilesResultTag family = BuildingFilesResultTag::furniture;
  base::Array<std::string> variants;
};
CL_FIELDS(BuildingFilesResultFurniture, family, variants);
CL_TAG(BuildingFilesResultFurniture, family);

struct BuildingFilesResultBuildings {
  BuildingFilesResultTag family = BuildingFilesResultTag::buildings;
  base::Array<std::string> variants;
};
CL_FIELDS(BuildingFilesResultBuildings, family, variants);
CL_TAG(BuildingFilesResultBuildings, family);

using BuildingFilesResult = base::Union<BuildingFilesResultFurniture, BuildingFilesResultBuildings>;

base::Null<BuildingFilesResult> buildingFiles(std::string kind, WorldQuality quality);

}  // namespace cl::client
