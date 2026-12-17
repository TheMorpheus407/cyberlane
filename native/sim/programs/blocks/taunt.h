// Taunt (cc.taunt): forces the target to walk toward and basic-attack the caster while unable to cast Programs.
#pragma once

#include "base/base.h"
#include "sim/programs/types.h"

namespace cl::sim {

base::Ref<BlockSpec> ccTaunt();

}  // namespace cl::sim
