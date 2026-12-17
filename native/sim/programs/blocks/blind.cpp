// Blind (cc.blind): causes the target's basic attacks to miss for a duration.
#include "sim/programs/blocks/blind.h"
#include "sim/programs/blocks/common.h"

namespace cl::sim {

base::Ref<BlockSpec> ccBlind() {
  static thread_local const base::Ref<BlockSpec> value = makeAttackLockBlock(base::make<MakeAttackLockBlockCfg>({
      .id = MakeAttackLockBlockCfgId::cc_blind,
      .status = MakeAttackLockBlockCfgStatus::blind,
      .coeff = MakeAttackLockBlockCfgCoeff::blindPerSecond,
      .summary = "Causes the target's basic attacks to miss, dealing zero damage and triggering no on-hit Daemons.",
      .note = "Reduced by Control resilience. Counterplay: Programs and active abilities still land normally during a blind, and cleanse removes it.",
  }));
  return value;
}

}  // namespace cl::sim
