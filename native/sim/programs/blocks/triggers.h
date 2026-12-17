// Wave 4 Trigger blocks: trg.on_kill, trg.on_death, trg.on_cast, trg.on_program_hit, trg.low_health, trg.chance.
// Triggers are fired by programs/runtime.ts; every trigger is strictly deterministic (no randomness).
#pragma once

#include "base/base.h"
#include "sim/programs/types.h"

namespace cl::sim {

struct CheckAimlessN {
  base::Record<base::Array<double>> kids;
};
CL_FIELDS(CheckAimlessN, kids);

struct CheckAimlessNodesSpec {
  base::Opt<std::string> aim = base::none;
};
CL_FIELDS(CheckAimlessNodesSpec, aim);

struct CheckAimlessNodes {
  std::string block;
  base::Record<base::Array<double>> kids;
  base::Ref<CheckAimlessNodesSpec> spec;
};
CL_FIELDS(CheckAimlessNodes, block, kids, spec);

void checkAimless(base::Ref<CheckAimlessN> n, base::Array<base::Ref<CheckAimlessNodes>> nodes, base::Fn<void(std::string m)> err);

base::Ref<BlockSpec> trgOnKill();
base::Ref<BlockSpec> trgOnDeath();
base::Ref<BlockSpec> trgOnCast();
base::Ref<BlockSpec> trgOnProgramHit();
base::Ref<BlockSpec> trgLowHealth();
base::Ref<BlockSpec> trgChance();

}  // namespace cl::sim
