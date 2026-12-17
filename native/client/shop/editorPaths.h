#pragma once

#include <string>

#include "base/base.h"
#include "client/shop/editorPrimitives.h"
#include "sim/programs/types.h"

namespace cl::client {

struct PathStep {
  std::string slot;
  /** Position in a list slot, or null for a single slot. */
  base::Null<double> index;
};
CL_FIELDS(PathStep, slot, index);

/** "root.do[0].onHit[1]" -> [{ do, 0 }, { onHit, 1 }]; null if it is not a path. */
base::Null<base::Array<base::Ref<PathStep>>> parsePath(std::string path);

std::string formatPath(base::Array<base::Ref<PathStep>> steps);

std::string childPath(std::string parent, std::string slot, base::Null<double> index);

/** The value at a path, or undefined if there is nothing there. */
base::Json nodeAt(base::Ref<sim::ProgramDef> def, std::string path);

struct Parent {
  base::Ref<PlainNode> node;
  base::Ref<PathStep> step;
};
CL_FIELDS(Parent, node, step);

base::Null<base::Ref<Parent>> parentOf(base::Ref<sim::ProgramDef> def, std::string path);

}  // namespace cl::client
