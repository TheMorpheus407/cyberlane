#pragma once

#include <string>

#include "base/base.h"
#include "sim/content/data.h"

namespace cl::client {

struct ServiceCourtSite {
  std::string type;
  std::string id;
};
CL_FIELDS(ServiceCourtSite, type, id);

struct ServiceCourtResult {
  double tile;
  std::string title;
};
CL_FIELDS(ServiceCourtResult, tile, title);

base::Opt<base::Ref<ServiceCourtResult>> serviceCourt(base::Ref<ServiceCourtSite> site);

struct YardSurfacePlanResultRegions {
  double x;
  double z;
  double radius;
  double stock;
};
CL_FIELDS(YardSurfacePlanResultRegions, x, z, radius, stock);

struct YardSurfacePlanResult {
  base::Uint8Array lookup;
  base::Array<base::Ref<YardSurfacePlanResultRegions>> regions;
};
CL_FIELDS(YardSurfacePlanResult, lookup, regions);

base::Null<base::Ref<YardSurfacePlanResult>> yardSurfacePlan(base::Ref<sim::MapData> map);

struct ObjectiveMountsMap {
  base::Array<base::Ref<sim::MapObjective>> objectives;
};
CL_FIELDS(ObjectiveMountsMap, objectives);

struct ObjectiveMountsResult {
  std::string kind;
  double x;
  double y;
  double bottom;
  double yaw;
  double width;
  double depth;
  double height;
};
CL_FIELDS(ObjectiveMountsResult, kind, x, y, bottom, yaw, width, depth, height);

/** The mounting shoe under the Relay and the Wrecker, kept below a step: when the objective spawns its body sits on the same axis. */
base::Array<base::Ref<ObjectiveMountsResult>> objectiveMounts(base::Ref<ObjectiveMountsMap> map);

}  // namespace cl::client
