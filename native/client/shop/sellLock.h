#pragma once

#include <string>

#include "base/base.h"
#include "sim/pricing/preview.h"
#include "sim/systems/commands.h"
#include "sim/view/types.h"

namespace cl::client {

base::Record<double> remainingSellLocks(base::Ref<sim::PlayerView> view, double tickRate);

base::Array<std::string> restrictedEdits(base::Ref<sim::BuildRequest> current, base::Ref<sim::BuildRequest> next, base::Ref<sim::Preview> preview);

}  // namespace cl::client
