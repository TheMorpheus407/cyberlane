// Charm (cc.charm): forces the target to walk toward the caster at reduced speed, unable to attack or cast.
#include "sim/programs/blocks/charm.h"

#include "sim/programs/blocks/common.h"

namespace cl::sim {

base::Ref<BlockSpec> ccCharm() {
  static thread_local const base::Ref<BlockSpec> value = makeForcedControlBlock(base::make<MakeForcedControlBlockCfg>({
      .id = MakeForcedControlBlockCfgId::cc_charm,
      .status = MakeForcedControlBlockCfgStatus::charm,
      .coeff = MakeForcedControlBlockCfgCoeff::charmPerSecond,
      .summary = "Forces the target to walk toward the caster while slowed, unable to attack or cast Programs.",
      .note = "Subject to control fatigue and Control resilience; works on camp monsters (within camp leash, capped at 2 s) and the marching "
              "Wrecker mech (capped at 2 s); pit Wrecker and Relay are excluded. Counterplay: cleanse, spell shield, and Control resilience "
              "cut or negate it; body-blocking or dodging the delivery prevents the pull-in.",
      .slowDoc = "Movement speed reduction while walking toward the caster.",
      .slowDef = 0.35,
      .lockMul = 1,
      .holdMul = 1,
  }));
  return value;
}

}  // namespace cl::sim
