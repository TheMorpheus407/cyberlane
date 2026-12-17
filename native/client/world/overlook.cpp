#include "client/world/overlook.h"

#include "client/world/buildings/lowerCity.h"

namespace cl::client {

/**
 * The floor of the lower street under a base's two openings: from the base to the map edge behind it and as far
 * north as the openings reach. Under the closed deck around them it is hidden.
 */
base::Ref<BaseDropFloorResult> baseDropFloor(base::Ref<BaseDropFloorMap> map, base::Ref<BaseDropFloorBase> base_) {
  const double reach = base_->r + BASE_DROP_REACH;
  const double outer = base_->x < map->width / 2 ? base::max(0, base_->x - reach) : base::min(map->width, base_->x + reach);
  return base::make<BaseDropFloorResult>({.west = base::min(outer, base_->x),
                                          .east = base::max(outer, base_->x),
                                          .north = base::max(0, base_->y - reach),
                                          .south = base_->y + OVERLOOK_UNDERCUT});
}

/** Depth of the curb's wall casting: the opening begins behind it. */
constexpr double BALUSTRADE = 0.62;

base::Null<base::Ref<Overlook>> southOverlook(base::Ref<SouthOverlookMap> map) {
  if (map->id != "district") return base::none;
  // The two lane capsules that meet at the bottom lane's southernmost point.
  const auto lane = map->walkable.flatMap([&](sim::WalkShape s) {
    const auto sCapsule = s.tryAs<sim::CapsuleShape>();
    return sCapsule && sCapsule->tag == "lane" ? base::Array<base::Ref<sim::CapsuleShape>>{*sCapsule} : base::Array<base::Ref<sim::CapsuleShape>>{};
  });
  if (!base::truthy(lane.length())) return base::none;
  const auto west =
      lane.slice(1).reduce([&](base::Ref<sim::CapsuleShape> a, base::Ref<sim::CapsuleShape> b) { return b->by > a->by ? b : a; }, lane[0]);
  const auto east = lane.find([&](base::Ref<sim::CapsuleShape> s) { return s->ax == west->bx && s->ay == west->by; });
  if (!east) return base::none;
  const double slope = (west->by - west->ay) / (west->bx - west->ax);
  return base::make<Overlook>({.west = west->ax + 2,
                               .east = east->bx - 2,
                               .apexX = west->bx,
                               .apexY = west->by + west->r + BALUSTRADE,
                               .slope = slope,
                               .floor = cityLevels()->gallery});
}

/** The opening's north edge at an x between its west and east ends. */
double overlookNorth(base::Ref<Overlook> o, double x) {
  return o->apexY - base::abs(x - o->apexX) * o->slope;
}

bool inOverlook(base::Null<base::Ref<Overlook>> o, double x, double y) {
  return o && x > o->west && x < o->east && y > overlookNorth(*o, x);
}

/** Whether a box (map coordinates) reaches into the opening. The north edge is highest at the apex. */
bool boxInOverlook(base::Null<base::Ref<Overlook>> o, base::Ref<BoxInOverlookBox> box) {
  if (!o || box->right <= o->west || box->left >= o->east) return false;
  const double left = base::max(box->left, o->west), right = base::min(box->right, o->east);
  return box->bottom > base::min(overlookNorth(*o, left), overlookNorth(*o, right));
}

/** Uniform values for OVERLOOK_GLSL; an opening that contains nothing where the map has none. */
base::Ref<OverlookUniformsResult> overlookUniforms(base::Null<base::Ref<Overlook>> o) {
  return o ? base::make<OverlookUniformsResult>({.overlook = {o->west, o->east, o->apexX, o->apexY}, .overlookSlope = o->slope})
           : base::make<OverlookUniformsResult>({.overlook = {1, 0, 0, 1e9}, .overlookSlope = 0});
}

}  // namespace cl::client
