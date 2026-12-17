#pragma once

#include "base/base.h"
#include "sim/content/data.h"

namespace cl::client {

struct LaneSectionResult {
  double z;
  double yaw;
};
CL_FIELDS(LaneSectionResult, z, yaw);

base::Null<base::Ref<LaneSectionResult>> laneSection(base::Ref<sim::MapLane> lane, double x);

}  // namespace cl::client
