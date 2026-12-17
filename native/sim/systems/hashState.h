// Hash of the world state. Covers everything that influences the future of the match; derived data (spatial
// index, search buffers) and the event lists of the window are left out.
#pragma once

#include "base/base.h"
#include "sim/types.h"

#include <string>

namespace cl::sim {

std::string hashWorld(base::Ref<World> world);

}  // namespace cl::sim
