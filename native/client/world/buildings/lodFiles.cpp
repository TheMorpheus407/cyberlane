#include "client/world/buildings/lodFiles.h"

#include "client/game/render/quality.h"
#include "client/world/buildings/catalog.h"
#include "client/world/buildings/detail.h"
#include "client/world/propFiles.h"

namespace cl::client {

static base::Json tierTable();
static base::Record<base::Json> buildingTiers();
static base::Record<std::string> furniture();

static base::Json tierTable() {
  static thread_local const base::Json value = base::readJsonFile(base::repoPath("art/world/gen/buildings/tiers.json"));
  return value;
}

static base::Record<base::Json> buildingTiers() {
  static thread_local const base::Record<base::Json> value = tierTable().asObject();
  return value;
}

static base::Record<std::string> furniture() {
  static thread_local const base::Record<std::string> value = {{"vehicle", "service-truck"},       {"planter", "planter"},
                                                               {"planter-hazel", "planter-hazel"}, {"planter-rain", "planter-rain"},
                                                               {"market-hauler", "market-hauler"}, {"bench", "bench"}};
  return value;
}

/** Benches, planters and parked vans: street furniture, not architecture. */
bool isStreetFurniture(std::string kind) {
  return furniture().has(kind);
}

base::Null<BuildingFilesResult> buildingFiles(std::string kind, WorldQuality quality) {
  const auto prop = furniture().get(kind).orElse("");
  const auto asset = buildingAssets().get(kind);
  if (prop.empty() && !asset.has()) return base::none;
  const auto tiers = detailLevels().slice(0, detailLevels().indexOf(quality) + 1);
  if (!prop.empty())
    return BuildingFilesResult(
        base::make<BuildingFilesResultFurniture>({.family = BuildingFilesResultTag::furniture, .variants = propFiles(prop, quality)}));
  // Each tier draws its own file; the top setting ends on the generator's full delivery where the building has one.
  // The top setting starts on the medium file, so no low shell is fetched on the way up.
  const base::Array<std::string> variants = tiers.map([&](WorldQuality tier) {
    return base::field<std::string>(*asset, base::str(quality == WorldQuality::high && tier == WorldQuality::low ? WorldQuality::medium : tier));
  });
  if (quality == WorldQuality::high && buildingTiers().get(kind).orElse(base::JsonObject{}).asObject().has("ultra"))
    variants.push(kind + "-ultra.glb");
  return BuildingFilesResult(base::make<BuildingFilesResultBuildings>({.family = BuildingFilesResultTag::buildings, .variants = variants}));
}

}  // namespace cl::client
