#include "client/world/edgeStock.h"

#include "base/inexact.h"

namespace cl::client {

bool isWallRun(base::Ref<WorldPlacement> p) {
  return p->layer == Layer::wall && !base::startsWith(p->part, "wall_corner") && p->part != "wall_end";
}

/** The shoulders of the castings project beyond their foot. Seat the toe on a low course inside the surveyed box. */
base::Ref<WorldPlacement> wallSill(base::Ref<WorldPlacement> p, base::Ref<KitDims> wall, base::Ref<KitDims> curb) {
  const double width = (wall->bbox_max[0] - wall->bbox_min[0]) * p->sx;
  const double depth = base::min(curb->dims[2], (wall->bbox_max[2] - wall->bbox_min[2]) * p->sz);
  const double toe = wall->bbox_max[2] * p->sz - depth / 2;
  return place("curb_2m", Layer::edge, p->x + base::inexact::sin(p->yaw) * toe, p->y + base::inexact::cos(p->yaw) * toe, p->yaw,
               base::make<PlaceOpts>({.elev = p->elev - .025, .sx = width / curb->dims[0], .sy = .5, .sz = depth / curb->dims[2]}));
}

/** Major frontage changes at block boundaries. Base overlooks and north-facing lane shopfronts use open railings; camp pits, objective arenas, and south banks retain solid dark armored walls so exterior light stays occluded. */
std::string edgeStock(double x, double y, double length, base::Null<FloorKind> kind, bool big, double ny) {
  if (kind == FloorKind::base_ && length >= 1.55) return "frontage_rail_4m";
  if (kind == FloorKind::lane && ny > 0.35 && length >= 1.65) return "frontage_rail_4m";
  const double block = base::floor(x / 21) + base::floor(y / 17);
  if (big && kind == FloorKind::lane && base::mod(block, 3) == 0) return "frontage_rail_4m";
  // Enclosed camp pits and Relay/Wrecker arenas use continuous solid armored barricades
  // rather than pale see-through fences so pit floors never leak outside signage reflections.
  if (kind == FloorKind::trench) return big ? "wall_4m" : "wall_2m";
  if (length >= 2.6 && kind == FloorKind::alley && base::mod(block, 5) == 0) return "service_fence_2m";
  return big ? "wall_4m" : "wall_2m";
}

}  // namespace cl::client
