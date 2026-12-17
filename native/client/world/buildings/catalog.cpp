#include "client/world/buildings/catalog.h"

#include "client/world/buildings/objectiveLandmarks.h"
#include "client/world/buildings/residences.h"

namespace cl::client {

base::Record<base::Array<double>> pocketDimensions() {
  static thread_local const base::Record<base::Array<double>> value = {
      {"parcel-window", {2.6, 1.94, 2.95}}, {"canteen-window", {2.25, 2.41, 3}},  {"meter-room", {1.68, 1.45, 1.88}},
      {"cooler-booth", {1.58, 1.36, 1.93}}, {"parts-locker", {2.05, 1.12, 2.06}}, {"stair-hall", {1.68, 1.85, 3.68}},
  };
  return value;
}

bool openBay(std::string kind) {
  return base::Array<std::string>{"meter-room", "parts-locker", "cooler-booth"}.includes(kind);
}

base::Record<base::Array<double>> arcadeEnvelopes() {
  static thread_local const base::Record<base::Array<double>> value = [] {
    const base::Record<base::Array<double>> result = {
        {"bao-arcade", {9.4, 3.15, 6.05}},    {"longwave-arcade", {10.4, 3.5, 6.75}}, {"credence-gallery", {9.6, 3.94, 6.05}},
        {"service-row", {7.6, 5.60, 4.37}},   {"market-hall", {8.2, 4.19, 3.81}},     {"credence-bourse", {4.8, 4.95, 4.91}},
        {"rail-terrace", {9.2, 2.72, 6.68}},  {"kestrel-garage", {7.8, 4.13, 5.45}},  {"bao-corner", {6.6, 3.22, 5.16}},
        {"wash-terrace", {11.0, 4.02, 7.75}},
    };
    result.assign(residentialEnvelopes());
    return result;
  }();
  return value;
}

namespace {
using Arcade = base::Record<base::Array<double>>::Key;
}  // namespace

base::Array<BuildingName> buildingNames() {
  static thread_local const base::Array<BuildingName> value =
      base::Array<BuildingName>{
          BuildingName::credence,     BuildingName::bao,        BuildingName::kestrel, BuildingName::longwave,      BuildingName::overvolt,
          BuildingName::spotless,     BuildingName::holdfast,   BuildingName::charge,  BuildingName::tenement,      BuildingName::courtyard,
          BuildingName::corner_house, BuildingName::substation, BuildingName::kiosk,   BuildingName::transit_booth,
      }
          .concat(pocketDimensions().keys().map([](std::string key) { return *base::enumFrom<BuildingName>(key); }))
          .concat(arcadeEnvelopes().keys().map([](Arcade key) { return *base::enumFrom<BuildingName>(key); }))
          .concat(objectiveLandmarkDimensions().keys().map([](std::string key) { return *base::enumFrom<BuildingName>(key); }));
  return value;
}

base::Record<base::Ref<LodFiles>> buildingAssets() {
  static thread_local const base::Record<base::Ref<LodFiles>> value = [] {
    const base::Record<base::Ref<LodFiles>> result;
    for (const auto& name : buildingNames()) {
      result.set(base::str(name), base::make<LodFiles>({
                                      .high = base::str(name) + "-high.glb",
                                      .medium = base::str(name) + "-medium.glb",
                                      .low = base::str(name) + "-low.glb",
                                  }));
    }
    return result;
  }();
  return value;
}

}  // namespace cl::client
