// Disarm (cc.disarm): prevents the target from launching basic attacks for a duration.
#include "sim/programs/blocks/disarm.h"
#include "sim/programs/blocks/common.h"

namespace cl::sim {

base::Ref<BlockSpec> ccDisarm() {
  static thread_local const base::Ref<BlockSpec> value = makeAttackLockBlock(base::make<MakeAttackLockBlockCfg>({
      .id = MakeAttackLockBlockCfgId::cc_disarm,
      .status = MakeAttackLockBlockCfgStatus::disarm,
      .coeff = MakeAttackLockBlockCfgCoeff::disarmPerSecond,
      .summary = "Prevents the target from launching basic attacks for a duration; movement and Program casts remain available.",
      .note = "Reduced by Control resilience. Counterplay: Programs still cast normally, and cleanse or spell shield answers it.",
  }));
  return value;
}

}  // namespace cl::sim
