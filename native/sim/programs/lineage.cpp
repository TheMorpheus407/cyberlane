// Lineage of Program damage: who owns it, which Program dealt it, and through which chain of blocks it came
// about. Damage keeps this for as long as it exists, also after its owner died or rebuilt (v2 sections 11, 12).
#include "sim/programs/lineage.h"
#include "sim/programs/runtimeTypes.h"
#include "sim/programs/types.h"

namespace cl::sim {

/** The lineage of a damage instance, or null for damage that no Program dealt (basic attacks, Drones, towers). */
base::Null<base::Ref<Lineage>> lineageOf(base::Ref<DamageInstance> inst) {
  const auto x = inst->exec.orElse(base::none);
  if (!x || inst->node == base::none) return base::none;
  const auto node = x->prog->nodes[*inst->node];
  return base::make<Lineage>({
      .seat = x->seat,
      .programId = x->prog->id,
      .execId = x->id,
      .activationId = x->act->id,
      .kind = *base::enumFrom<LineageKind>(base::str(x->kind)),
      .chain = node->chain.slice(),
      .path = node->path,
  });
}

}  // namespace cl::sim
