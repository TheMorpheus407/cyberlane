// Area delivery blocks (del.line_area, del.cone, del.circle, del.nova).
#pragma once

#include "base/base.h"
#include "sim/programs/types.h"

namespace cl::sim {

base::Ref<BlockSpec> delLineArea();
base::Ref<BlockSpec> delCone();
base::Ref<BlockSpec> delCircle();
base::Ref<BlockSpec> delNova();

}  // namespace cl::sim
