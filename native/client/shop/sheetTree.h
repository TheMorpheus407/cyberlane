// Pure ProgramDef tree inspection & baseline diff helpers for the character-sheet shop.
#pragma once

#include <string>

#include "base/base.h"
#include "client/shop/sheetPairs.h"
#include "sim/programs/types.h"

namespace cl::client {

base::Null<base::Json> readNodeAtPath(base::Json root, std::string path);

base::Null<double> readFieldNumeric(base::Ref<sim::ProgramDef> def, std::string path, std::string field);

base::Null<base::Ref<sim::ProgramDef>> findTemplate(base::Ref<sim::ProgramDef> spell);

base::Json stripOptionalDefaults(base::Json value);

double countPrimaryDelta(base::Ref<sim::ProgramDef> spell, base::Ref<sim::ProgramDef> template_, base::Null<base::Ref<StepPair>> primary);

struct CollectExistingRechargeNodesResult {
  std::string block;
  std::string path;
};
CL_FIELDS(CollectExistingRechargeNodesResult, block, path);

base::Array<base::Ref<CollectExistingRechargeNodesResult>> collectExistingRechargeNodes(base::Ref<sim::ProgramDef> spell);

}  // namespace cl::client
