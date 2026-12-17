// Disarm (cc.disarm): prevents the target from launching basic attacks for a duration.
#pragma once

#include "base/base.h"
#include "sim/programs/types.h"

namespace cl::sim {

base::Ref<BlockSpec> ccDisarm();

}  // namespace cl::sim
