// Triggers (trg.*), stacks (stk.*), recharge changes (cd.*) and conditions (cnd.*).
// Triggers are fired by the runtime (programs/runtime.ts); they define when and what, and how often for the price.
#pragma once

#include "base/base.h"
#include "sim/programs/types.h"

namespace cl::sim {

base::Ref<BlockSpec> trgOnAttackHit();
base::Ref<BlockSpec> trgPeriodic();
base::Ref<BlockSpec> stkStack();
base::Ref<BlockSpec> cdReduce();
base::Ref<BlockSpec> cndHp();
base::Ref<BlockSpec> cndTimeInState();

}  // namespace cl::sim
