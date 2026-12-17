#pragma once

#include "base/base.h"
#include "client/game/guide/laneGuideModel.h"
#include "sim/content/data.h"

namespace cl::client {

struct ProjectResult : sim::Point {
  bool visible;
};
CL_FIELDS_EXTENDS(ProjectResult, sim::Point, visible);

using Project = base::Fn<base::Ref<ProjectResult>(double x, double height, double y)>;

CL_ENUM(PlacementTag, ground, follow);

struct PlacementGround {
  PlacementTag kind = PlacementTag::ground;
  double x;
  double y;
  double angle;
};
CL_FIELDS(PlacementGround, kind, x, y, angle);
CL_TAG(PlacementGround, kind);

struct PlacementFollow {
  PlacementTag kind = PlacementTag::follow;
};
CL_FIELDS(PlacementFollow, kind);
CL_TAG(PlacementFollow, kind);

using Placement = base::Union<PlacementGround, PlacementFollow>;

Placement laneGuidePlacement(base::Array<base::Ref<LaneMark>> marks, base::Ref<sim::Point> self, double w, double h, Project project);

}  // namespace cl::client
