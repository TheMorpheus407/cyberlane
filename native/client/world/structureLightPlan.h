#pragma once

#include <string>

#include "base/base.h"
#include "sim/content/data.h"
#include "sim/view/types.h"

namespace cl::client {

struct LightSource {
  double x;
  double y;
  std::string kind;
  sim::StructureViewStatus status;
  bool visible;
  sim::TeamName team;
  bool vulnerable;
};
CL_FIELDS(LightSource, x, y, kind, status, visible, team, vulnerable);

/** The standing, visible structures within sight of a point, nearest first. */
base::Array<base::Ref<LightSource>> structureLightsNear(base::Array<base::Ref<LightSource>> sources, double x, double y);

}  // namespace cl::client
