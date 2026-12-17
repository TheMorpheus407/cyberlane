// Fear (cc.fear): forces the target to flee away from the caster at reduced speed, unable to attack or cast.
#include "sim/programs/blocks/fear.h"
#include "sim/programs/blocks/common.h"

namespace cl::sim {

base::Ref<BlockSpec> ccFear() {
  static thread_local const base::Ref<BlockSpec> value = makeForcedControlBlock(base::make<MakeForcedControlBlockCfg>({
      .id = MakeForcedControlBlockCfgId::cc_fear,
      .status = MakeForcedControlBlockCfgStatus::fear,
      .coeff = MakeForcedControlBlockCfgCoeff::fearPerSecond,
      .summary = "Forces the target to flee directly away from the caster while slowed, unable to attack or cast Programs.",
      .note = "Subject to control fatigue and Control resilience; works on camp monsters (within camp leash, capped at 2 s) and the marching Wrecker "
              "mech (capped at 2 s); pit Wrecker and Relay are excluded. Counterplay: fleeing away can create space for the victim if mispositioned; "
              "cleanse, Control resilience, and spell shield counter it.",
      .slowDoc = "Movement speed reduction while fleeing.",
      .slowDef = 0.3,
      .lockMul = 0.85,
      .holdMul = 0.9,
  }));
  return value;
}

}  // namespace cl::sim
