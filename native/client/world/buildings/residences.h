#pragma once

#include "base/base.h"
#include "client/world/buildings/layout.h"

namespace cl::client {

base::Record<base::Array<double>> residentialEnvelopes();

/** Keep a block's first residential landmark, then select a different roofline on nearby surveyed lots. */
CL_ENUM_NAMED(House, (tenement, "tenement"), (courtyard, "courtyard"), (courtyard_west, "courtyard-west"), (trades_house, "trades-house"),
              (laundry_roof, "laundry-roof"), (brass_walkup, "brass-walkup"));

using Envelopes = base::Record<base::Array<double>, House>;

void residentialLots(base::Array<base::Ref<BuildingPlace>> places, Envelopes envelopes);

}  // namespace cl::client
