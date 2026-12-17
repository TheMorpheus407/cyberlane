// Activation blocks: how a Program is set off (act.*) and what a use costs at run time (res.cost).
// The runtime (programs/runtime.ts) drives roots itself, so these blocks have no resolver of their own; they
// define parameters, structure and price.
#pragma once

#include "base/base.h"
#include "sim/programs/types.h"

namespace cl::sim {

base::Ref<BlockSpec> actActive();
base::Ref<BlockSpec> actPassive();
base::Ref<BlockSpec> actChannel();
base::Ref<BlockSpec> actToggle();
base::Ref<BlockSpec> actCharges();
base::Ref<BlockSpec> actRecast();
base::Ref<BlockSpec> actStage();
base::Ref<BlockSpec> resCost();

}  // namespace cl::sim
