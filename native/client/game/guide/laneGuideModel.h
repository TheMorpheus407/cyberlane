#pragma once

#include "base/base.h"
#include "client/game/nav.h"
#include "sim/content/data.h"

namespace cl::client {

struct LaneMark : sim::Point {
  base::Ref<sim::Point> direction;
};
CL_FIELDS_EXTENDS(LaneMark, sim::Point, direction);

struct Walker : sim::Point {
  bool alive;
  bool inBase;
};
CL_FIELDS_EXTENDS(Walker, sim::Point, alive, inBase);

class LaneGuideModel {
 private:
  const base::Array<sim::WalkShape> laneFloors;
  const base::Ref<sim::Point> exit;
  const base::Ref<Nav> nav;
  base::Null<base::Ref<sim::Point>> origin = base::none;

 public:
  bool finished = false;
  base::Array<base::Ref<LaneMark>> marks = {};

  LaneGuideModel(base::Ref<sim::MapData> map, sim::TeamName team, base::Ref<Nav> nav);

  void ordered(base::Ref<Walker> self);
  void observe(base::Ref<Walker> self);
};

}  // namespace cl::client
