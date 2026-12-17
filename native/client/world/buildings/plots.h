#pragma once

#include "base/base.h"
#include "client/world/shopPlan.h"

namespace cl::client {

struct Plot {
  base::Ref<Bounds> bounds;
  base::Ref<StreetVolume> volume;
};
CL_FIELDS(Plot, bounds, volume);

class Plots {
 private:
  base::Map<double, base::Map<double, base::Array<base::Ref<Plot>>>> rows;

 public:
  void add(base::Ref<StreetVolume> volume);
  bool available(base::Ref<StreetVolume> volume, base::Ref<Bounds> bounds);
};

}  // namespace cl::client
