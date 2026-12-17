#pragma once

#include <string>

#include "base/base.h"
#include "sim/pricing/preview.h"
#include "sim/programs/types.h"
#include "sim/shop/types.h"

namespace cl::client {

struct Upgrade {
  std::string id;
  std::string label;
  std::string block;
  std::string field;
  sim::StepKind kind;
  sim::StepDirection direction;
  bool addition;
  std::string before;
  std::string after;
  base::Opt<std::string> resolvedBefore = base::none;
  base::Opt<std::string> resolvedAfter = base::none;
  double cost;
  double refund;
  base::Fn<base::Ref<sim::ProgramDef>(base::Ref<sim::ProgramDef> def)> apply;
};
CL_FIELDS(Upgrade, id, label, block, field, kind, direction, addition, before, after, resolvedBefore, resolvedAfter, cost, refund, apply);

/** All valid catalogue steps (up, down, scaling, additions, removals) for one Program, delegated to the core catalogue. */
base::Array<base::Ref<Upgrade>> upgrades(base::Ref<sim::ProgramDef> def, base::Ref<sim::Preview> preview, base::Record<double> augments = {});

}  // namespace cl::client
