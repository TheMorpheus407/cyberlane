// Delivery blocks (del.*): targeted, self, line skillshot, empowered attack, delay timer, and global.
// Area deliveries (line_area, cone, circle, nova) live in delArea.ts.
#pragma once

#include "base/base.h"
#include "sim/programs/blocks/delArea.h"
#include "sim/programs/types.h"

namespace cl::sim {

base::Ref<BlockSpec> delSelf();
base::Ref<BlockSpec> delTargetEnemy();
base::Ref<BlockSpec> delTargetAlly();

/**
 * Share of a travelling shot's range inside which a target cannot leave its path:
 * d_safe = shotSpeed * ((halfWidth + radius) / targetSpeed + reaction - windUp), clamped to the range.
 */
double lineSafeDistance(base::Ref<Pricer> pr, double speed, double width, double windUp, double range);

base::Ref<BlockSpec> delLine();
base::Ref<BlockSpec> delAttack();
base::Ref<BlockSpec> delDelay();
base::Ref<BlockSpec> delGlobal();

}  // namespace cl::sim
