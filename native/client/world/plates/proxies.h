// Proxy of packages/client/src/game/world/plates/proxies.ts: the part of that file that is plain logic,
// lifted out for the port by port/client/lift.ts (port/client/decisions.tsv). Generated; the browser client does not import it.
#pragma once

#include <string>

#include "base/base.h"
#include "client/world/fixtures.h"
#include "client/world/shopPlan.h"

namespace cl::client {

CL_ENUM(ProxyCounter, bao, charge, salvage, vendor);

struct Proxy : StreetVolume {
  double bottom;
  std::string kind;
  base::Opt<Fixture> fixture = base::none;
  base::Opt<ShopName> retail = base::none;
  base::Opt<ProxyCounter> counter = base::none;
};
CL_FIELDS_EXTENDS(Proxy, StreetVolume, bottom, kind, fixture, retail, counter);

}  // namespace cl::client
