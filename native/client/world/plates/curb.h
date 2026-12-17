#pragma once

#include "base/base.h"
#include "client/world/plates/proxies.h"
#include "client/world/worldPlan.h"
#include "sim/content/data.h"

namespace cl::client {

struct CurbFurnitureResult : Proxy {
  bool curb = true;
};
CL_FIELDS_EXTENDS(CurbFurnitureResult, Proxy, curb);

/** Allow room on the apron for the roof silhouette as seen from the match camera. */
base::Array<base::Ref<CurbFurnitureResult>> curbFurniture(base::Ref<sim::MapData> map, base::Ref<WorldPlan> plan);

}  // namespace cl::client
