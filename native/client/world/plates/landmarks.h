#pragma once

#include <string>

#include "base/base.h"
#include "client/world/plates/proxies.h"
#include "client/world/worldPlan.h"
#include "sim/content/data.h"

namespace cl::client {

struct Landmark : Proxy {
  std::string site;
};
CL_FIELDS_EXTENDS(Landmark, Proxy, site);

struct WashCourtCountersResult : Proxy {
  bool curb = true;
};
CL_FIELDS_EXTENDS(WashCourtCountersResult, Proxy, curb);

base::Array<base::Ref<WashCourtCountersResult>> washCourtCounters(base::Ref<sim::MapData> map, base::Ref<WorldPlan> plan);

base::Array<base::Ref<Landmark>> yardLandmarks(base::Ref<sim::MapData> map, base::Ref<WorldPlan> plan);

}  // namespace cl::client
