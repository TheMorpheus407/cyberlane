// Healing reduction (st.heal_reduction): reduces incoming Integrity heals, life drain and natural regeneration
// by a share for a duration.
// Counterplay: base fountain regeneration is unaffected; shields are unaffected; `def.cleanse` (scope `all`) removes it.
#pragma once

#include "base/base.h"
#include "sim/programs/types.h"

namespace cl::sim {

base::Ref<BlockSpec> stHealReduction();

}  // namespace cl::sim
