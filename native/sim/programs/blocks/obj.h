// Resource/recharge boost (st.boost) and orbiting vision Sensors (wld.sensor). Used both by neutral camp buffs
// (M5) and as purchasable Program blocks in BLOCKS, with price terms and counterplay.
#pragma once

#include "base/base.h"
#include "sim/programs/types.h"

namespace cl::sim {

base::Ref<BlockSpec> stBoost();

base::Ref<BlockSpec> wldSensor();

/** Sensors fly to their place around their owner; remote wards expire when their timers end. */
void moveSensors(base::Ref<Rt> rt);

}  // namespace cl::sim
