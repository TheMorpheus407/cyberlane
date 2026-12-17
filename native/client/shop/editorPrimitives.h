#pragma once

#include <string>

#include "base/base.h"
#include "sim/programs/types.h"

namespace cl::client {

using Blocks = base::Record<base::Ref<sim::BlockSpec>>;
using Category = sim::Category;
using SlotTarget = sim::SlotSpecTarget;

/** One node of a definition as players write it. */
struct PlainNode : base::Record<base::Json> {
  std::string block;
};
CL_FIELDS(PlainNode, block);

/** The numeric side of a parameter, also used for the parts of an amount and for the proc coefficient. */
struct NumberDomain {
  double min;
  double max;
  base::Opt<bool> integer = base::none;
  /** Overrides the step derived from the range. */
  base::Opt<double> step = base::none;
};
CL_FIELDS(NumberDomain, min, max, integer, step);

bool isObject(base::Json v);

bool isNode(base::Json v);

bool own(base::Record<base::Json> o, std::string key);

/** Deep copy of plain JSON. */
template <class T>
T clone(T v) {
  return base::toJson(v).isUndefined() ? v : base::deepClone(v);
}

bool isFiniteNumber(base::Json v);

}  // namespace cl::client
