// Sticky hit rule (hit.stick): attaches a travelling shot's `onEnd` payload to the first unit hit until `delay`
// seconds pass, then detonates at that unit's live position.
// Counterplay: visible timer icon on the stuck unit; `def.cleanse` with scope `all` strips the charge early;
// stasis or shields absorb the detonation; allies spread away before the fuse ends.
#pragma once

#include "base/base.h"
#include "sim/programs/types.h"

namespace cl::sim {

base::Ref<BlockSpec> hitStick();

}  // namespace cl::sim
