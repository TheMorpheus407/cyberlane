// Fear (cc.fear): forces the target to flee away from the caster at reduced speed, unable to attack or cast.
#pragma once

#include "base/base.h"
#include "sim/programs/types.h"

namespace cl::sim {

base::Ref<BlockSpec> ccFear();

}  // namespace cl::sim
