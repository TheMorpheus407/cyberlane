// Core-owned plain-word display labels and structured counterplay for every registered block, parameter, and slot.
// Attached to every BlockSpec at registration in registry.ts so shops, editors, and Lua tools read one source of truth.
#pragma once

#include "base/base.h"
#include "sim/programs/types.h"

namespace cl::sim {

struct BlockMetaEntry {
  std::string label;
  std::string counterplay;
};
CL_FIELDS(BlockMetaEntry, label, counterplay);

base::Record<base::Ref<BlockMetaEntry>> BLOCK_META();

base::Record<std::string> PARAM_LABELS();

base::Record<std::string> SLOT_LABELS();

/** Attaches core-owned label, counterplay, parameter labels, and slot labels onto a BlockSpec. */
base::Ref<BlockSpec> attachBlockMeta(base::Ref<BlockSpec> spec);

}  // namespace cl::sim
