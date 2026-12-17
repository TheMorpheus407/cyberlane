// Healing and shields (def.*), and the stat changes of st.* and vis.reveal. Reactive defences are priced as if
// they always came in time (spec v3 section 8): a script places them perfectly.
#pragma once

#include "base/base.h"
#include "sim/programs/types.h"

namespace cl::sim {

base::Ref<BlockSpec> defHeal();
base::Ref<BlockSpec> defShield();
base::Ref<BlockSpec> stBuff();
base::Ref<BlockSpec> stDebuff();
base::Ref<BlockSpec> stVulnerable();
base::Ref<BlockSpec> visReveal();

}  // namespace cl::sim
