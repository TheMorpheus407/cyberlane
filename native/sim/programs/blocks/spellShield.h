// Spell shield (def.spell_shield): blocks the next hostile Program activation(s) hitting the unit.
#pragma once

#include "base/base.h"
#include "sim/programs/types.h"

namespace cl::sim {

base::Ref<BlockSpec> defSpellShield();

}  // namespace cl::sim
