// Shared target rules: who may be attacked by whom.
#pragma once

#include <string>

#include "base/base.h"
#include "sim/types.h"

namespace cl::sim {

/** Target that exists, lives and can take damage right now. */
bool isAttackable(base::Ref<Entity> t);

/** Autonomous units (Drones, structures, summons) only ever attack enemy combat units that their team sees. */
bool isEnemyTarget(base::Ref<Entity> a, base::Ref<Entity> t);

/**
 * Why an Operative may not attack a target, or null if it may. Own Drones are legal targets only with the
 * explicit `allowOwn` switch of the command (deny); nothing else on the own team can be attacked.
 */
base::Null<std::string> attackBlockReason(base::Ref<Entity> a, base::Opt<base::Ref<Entity>> t, bool allowOwn);

}  // namespace cl::sim
