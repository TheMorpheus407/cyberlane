#pragma once

#include "base/base.h"
#include "sim/systems/events.h"

namespace cl::client {

// Snapshots bracket up to a command window of hits. Use the previous bar until
// each contact tick, then reconcile regeneration and rounding with the next snapshot.
double contactIntegrity(double start, double end, double target, base::Array<sim::ViewEvent> events, double tick);

double meterLoss(double before, double after, double amount);

}  // namespace cl::client
