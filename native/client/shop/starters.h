#pragma once

#include <string>

#include "base/base.h"
#include "sim/programs/runtimeTypes.h"
#include "sim/programs/types.h"

namespace cl::client {

base::Array<base::Ref<sim::ProgramDef>> CATALOGUE_PROGRAMS();
base::Array<base::Ref<sim::ProgramDef>> STARTERS();
base::Array<base::Ref<sim::ProgramDef>> PASSIVES();

std::string amountLabelForBlock(std::string block);

struct StarterFactsResult {
  std::string label;
  std::string value;
};
CL_FIELDS(StarterFactsResult, label, value);

base::Array<base::Ref<StarterFactsResult>> starterFacts(base::Ref<sim::CompiledProgram> program,
                                                        base::Opt<base::Ref<sim::Standing>> standing = base::none);

}  // namespace cl::client
