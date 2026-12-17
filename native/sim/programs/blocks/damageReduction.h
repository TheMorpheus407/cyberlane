// Damage reduction (def.damage_reduction): reduces incoming Kinetic and Tech damage by a percentage and/or flat amount.
#pragma once

#include "base/base.h"
#include "sim/programs/types.h"

namespace cl::sim {

base::Ref<BlockSpec> defDamageReduction();

}  // namespace cl::sim
