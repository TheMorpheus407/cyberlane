// Invulnerability (def.invulnerable): blocks all incoming damage while allowing movement, attacks and casts.
#pragma once

#include "base/base.h"
#include "sim/programs/types.h"

namespace cl::sim {

base::Ref<BlockSpec> defInvulnerable();

}  // namespace cl::sim
