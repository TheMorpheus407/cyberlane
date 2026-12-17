#pragma once

#include <string>

#include "base/base.h"
#include "client/game/timeline.h"
#include "sim/systems/events.h"
#include "sim/view/types.h"

namespace cl::client {

struct SampleEntities {
  double id;
  sim::EntityViewKind kind;
  std::string subtype;
  base::Null<double> sourceId;
  base::Null<double> targetId;
  double x;
  double y;
  double radius;
  base::Opt<base::Null<std::string>> program = base::none;
};
CL_FIELDS(SampleEntities, id, kind, subtype, sourceId, targetId, x, y, radius, program);

struct SampleStructures {
  double id;
  double x;
  double y;
  double radius;
};
CL_FIELDS(SampleStructures, id, x, y, radius);

struct ShotContactsSample {
  double tick;
  base::Array<base::Ref<SampleEntities>> entities;
  base::Array<base::Ref<SampleStructures>> structures;
  base::Array<sim::ViewEvent> events;
};
CL_FIELDS(ShotContactsSample, tick, entities, structures, events);

struct Approach {
  double start;
  double end;
  double x;
  double y;
  double dx;
  double dy;
};
CL_FIELDS(Approach, start, end, x, y, dx, dy);

// Two consecutive snapshots bracket a disappearance. The damage tick can be anywhere
// between them, including several rendered frames before the empty snapshot takes over.
base::Map<double, base::Ref<Approach>> finalApproaches(base::Ref<ShotContactsSample> a, base::Ref<ShotContactsSample> b);

class ShotContacts {
 private:
  const base::WeakMap<base::Ref<sim::PlayerView>, base::Map<double, base::Ref<Approach>>> bySnapshot = {};

 public:
  void observe(base::Null<base::Ref<sim::PlayerView>> previous, base::Ref<sim::PlayerView> view);

  base::Null<base::Ref<EntityState>> sample(base::Ref<EntityState> state, base::Null<base::Ref<sim::PlayerView>> later, double tick);
};

}  // namespace cl::client
