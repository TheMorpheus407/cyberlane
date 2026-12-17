// Ricochet hit rule (hit.bounce): redirects a travelling shot to the nearest unhit unit within `bounceRange`.
// Counterplay: spread beyond `bounceRange`, duck behind a projectile barrier, or dodge the opening shot.
#pragma once

#include "base/base.h"
#include "sim/programs/types.h"

namespace cl::sim {

base::Ref<BlockSpec> hitBounce();

}  // namespace cl::sim
