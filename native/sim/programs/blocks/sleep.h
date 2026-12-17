// Sleep (cc.sleep): full hard disable that breaks immediately on taking Integrity damage.
#pragma once

#include "base/base.h"
#include "sim/programs/types.h"

namespace cl::sim {

base::Ref<BlockSpec> ccSleep();

}  // namespace cl::sim
