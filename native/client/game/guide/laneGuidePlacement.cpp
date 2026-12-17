#include "client/game/guide/laneGuidePlacement.h"

#include "base/inexact.h"

namespace cl::client {

Placement laneGuidePlacement(base::Array<base::Ref<LaneMark>> marks, base::Ref<sim::Point> self, double w, double h, Project project) {
  const auto feet = project(self->x, 0, self->y);
  const auto bar = project(self->x, 2.6, self->y);
  const auto clearOfFigure = [&](double x, double y) {
    return base::abs(x - feet->x) > h * 0.13 || y < bar->y - h * 0.09 || y > feet->y + h * 0.09;
  };

  // A player who pans ahead can click the next piece of the route already on screen.
  for (const auto& mark : marks) {
    const auto p = project(mark->x, 0, mark->y);
    if (!p->visible || p->x < w * 0.05 || p->x > w * 0.95 || p->y < h * 0.18 || p->y > h * 0.73) continue;
    if (!clearOfFigure(p->x, p->y)) continue;
    const auto ahead = project(mark->x + mark->direction->x, 0, mark->y + mark->direction->y);
    return base::make<PlacementGround>(
        {.kind = PlacementTag::ground, .x = p->x, .y = p->y, .angle = base::inexact::atan2(ahead->y - p->y, ahead->x - p->x)});
  }
  return base::make<PlacementFollow>({.kind = PlacementTag::follow});
}

}  // namespace cl::client
