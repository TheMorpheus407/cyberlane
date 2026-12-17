#pragma once

#include "base/base.h"
#include "client/world/fields.h"
#include "client/world/streetPlan.h"
#include "sim/content/data.h"

namespace cl::client {

CL_ENUM(AccessCoverKind, grate, manhole);

struct AccessCover {
  AccessCoverKind kind;
  double x;
  double y;
  double angle;
  double width;
  double depth;
};
CL_FIELDS(AccessCover, kind, x, y, angle, width, depth);

base::Array<base::Ref<AccessCover>> accessPlan(base::Ref<sim::MapData> map, base::Ref<StreetPlan> routes, base::Ref<Field> walk);

}  // namespace cl::client
