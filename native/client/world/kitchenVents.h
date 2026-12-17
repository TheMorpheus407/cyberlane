#pragma once

#include "base/base.h"
#include "client/world/buildings/layout.h"

namespace cl::client {

struct KitchenVentsResult {
  double x;
  double y;
  double z;
  double channel;
  double phase;
};
CL_FIELDS(KitchenVentsResult, x, y, z, channel, phase);

base::Array<base::Ref<KitchenVentsResult>> kitchenVents(base::Array<base::Ref<BuildingPlace>> places);

}  // namespace cl::client
