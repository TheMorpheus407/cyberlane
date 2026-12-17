#pragma once

#include <string>

#include "base/base.h"
#include "client/world/plates/proxies.h"
#include "client/world/worldPlan.h"
#include "sim/content/data.h"

namespace cl::client {

struct CommercialBaysResult : Proxy {
  std::string sign;
};
CL_FIELDS_EXTENDS(CommercialBaysResult, Proxy, sign);

/** Two neighbours flank a lane junction. The survey locates a closed frontage on either side. */
base::Array<base::Ref<CommercialBaysResult>> commercialBays(base::Ref<sim::MapData> map, base::Ref<WorldPlan> plan);

}  // namespace cl::client
