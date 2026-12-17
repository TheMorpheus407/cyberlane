// Projectile block (def.projectile_block): deploys a barrier field that destroys incoming enemy projectiles.
#pragma once

#include "base/base.h"
#include "sim/programs/types.h"

namespace cl::sim {

base::Ref<BlockSpec> defProjectileBlock();

}  // namespace cl::sim
