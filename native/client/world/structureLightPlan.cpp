#include "client/world/structureLightPlan.h"

#include "base/inexact.h"
#include "sim/view/types.h"

namespace cl::client {

constexpr double RANGE = 27;

/** The standing, visible structures within sight of a point, nearest first. */
base::Array<base::Ref<LightSource>> structureLightsNear(base::Array<base::Ref<LightSource>> sources, double x, double y) {
  const auto distance = [&](base::Ref<LightSource> source) {
    return base::inexact::pow(source->x - x, 2) + base::inexact::pow(source->y - y, 2);
  };
  return sources
      .filter([&](base::Ref<LightSource> source) {
        return source->status == sim::StructureViewStatus::up && source->visible && distance(source) < RANGE * RANGE;
      })
      .sort([&](base::Ref<LightSource> a, base::Ref<LightSource> b) { return distance(a) - distance(b); });
}

}  // namespace cl::client
