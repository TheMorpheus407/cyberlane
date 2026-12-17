// Break (cc.break): suspends the target Operative's passive Programs (Daemons) for a duration (spec v3 section 7).
#pragma once

#include "base/base.h"
#include "sim/programs/types.h"

namespace cl::sim {

base::Ref<BlockSpec> ccBreak();

}  // namespace cl::sim
