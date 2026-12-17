// Wave 8 Expensive Signature blocks: def.revive, def.rewind, cc.time_stop, cc.banish, frm.stance, st.steal, cd.reset.
#pragma once

#include "base/base.h"
#include "sim/programs/types.h"

namespace cl::sim {

base::Ref<BlockSpec> defRevive();
base::Ref<BlockSpec> defRewind();
base::Ref<BlockSpec> ccTimeStop();
base::Ref<BlockSpec> ccBanish();
base::Ref<BlockSpec> frmStance();
base::Ref<BlockSpec> stSteal();
base::Ref<BlockSpec> cdReset();

}  // namespace cl::sim
