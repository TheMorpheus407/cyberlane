// Lineage of Program damage: who owns it, which Program dealt it, and through which chain of blocks it came
// about. Damage keeps this for as long as it exists, also after its owner died or rebuilt (v2 sections 11, 12).
#pragma once

#include "base/base.h"
#include "sim/types.h"

namespace cl::sim {

CL_ENUM(LineageKind, program, daemon);

struct Lineage {
  /** Seat of the owning player. */
  double seat;
  std::string programId;
  /** Id of the execution (one cast or one trigger firing) and of the causal root it belongs to. */
  double execId;
  double activationId;
  /** The trigger or the cast: "daemon" for triggered and always-on Programs, "program" for casts. */
  LineageKind kind;
  /** Block ids from the activation down to the block that dealt the damage. */
  base::Array<std::string> chain;
  /** Place of that block in the Program's tree (root.do[0].onHit[1]). */
  std::string path;
};
CL_FIELDS(Lineage, seat, programId, execId, activationId, kind, chain, path);

/** The lineage of a damage instance, or null for damage that no Program dealt (basic attacks, Drones, towers). */
base::Null<base::Ref<Lineage>> lineageOf(base::Ref<DamageInstance> inst);

}  // namespace cl::sim
