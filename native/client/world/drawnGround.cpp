// The ground the renderer draws at a map point, as worldView.ts and the painted plates lay it out: the walkable
// floor at 0, the bank's deck (the painted plates' receiver, or the kit roof where no plate is delivered), the
// gallery and street of the lower city outside the map, the promenade under District's opening, and the lower street
// under the open drops beside the bases (the plate shader cuts the deck there). Street dressing stands on the deck
// and is left out where the deck is open.
#include "client/world/drawnGround.h"

#include "base/inexact.h"
#include "client/world/buildings/lowerCity.h"
#include "client/world/fields.h"
#include "client/world/overlook.h"
#include "client/world/shopPlan.h"
#include "sim/content/data.h"

namespace cl::client {

/** The open terraces beside a base: the plate shader's inBaseOverlook (plates/material.ts), in map terms. */
bool inBaseDrop(base::Ref<sim::MapData> map, double x, double y) {
  for (const auto& base_ : map->bases) {
    const double side = base_->team == sim::TeamName::A ? -1 : 1;
    const double rx = x - base_->x, ry = y - base_->y;
    const double r = base::inexact::hypot(rx, ry);
    if (r <= base_->r + 0.45 || r > base_->r + BASE_DROP_REACH) continue;
    const double angle = base::inexact::atan2(rx * side, -ry);
    if ((angle > 0.42 && angle < 0.89) || (angle > 1.17 && angle < 1.62)) return true;
  }
  return false;
}

/** Where the bank has no deck: the drops beside the bases and District's opening over the lower promenade. */
base::Fn<bool(double, double)> openDrop(base::Ref<sim::MapData> map) {
  const auto overlook = southOverlook(base::make<SouthOverlookMap>({.id = map->id, .walkable = map->walkable}));
  return [=](double x, double y) {
    return x >= 0 && y >= 0 && x <= map->width && y <= map->height && (inOverlook(overlook, x, y) || inBaseDrop(map, x, y));
  };
}

/** Whether any part of a footprint reaches over an open drop (corners, edge midpoints and centre). */
bool overDrop(base::Fn<bool(double, double)> open, base::Ref<StreetVolume> v) {
  const double c = base::inexact::cos(v->yaw), s = base::inexact::sin(v->yaw);
  for (const auto& a : base::Array<double>{-0.5, 0, 0.5})
    for (const auto& b : base::Array<double>{-0.5, 0, 0.5}) {
      const double lx = a * v->width, lz = b * v->depth;
      if (open(v->x + lx * c + lz * s, v->y - lx * s + lz * c)) return true;
    }
  return false;
}

/**
 * The surfaces drawn at a point, highest first. `painted(x, y)`: whether a painted plate is delivered for the point's
 * cell (then the kit roof is left out and the plate's deck is the bank's top).
 */
base::Fn<base::Array<base::Ref<Surface>>(double, double)> drawnGround(base::Ref<sim::MapData> map, base::Ref<Field> walk,
                                                                      base::Fn<bool(double, double)> painted) {
  const auto overlook = southOverlook(base::make<SouthOverlookMap>({.id = map->id, .walkable = map->walkable}));
  const auto open = openDrop(map);
  return [=](double x, double y) {
    const double outside = base::max(-x, x - map->width, -y, y - map->height);
    if (outside > 0)
      return base::Array<base::Ref<Surface>>{outside <= cityLevels()->galleryDepth
                                                 ? base::make<Surface>({.y = cityLevels()->gallery, .kind = GroundKind::gallery})
                                                 : base::make<Surface>({.y = cityLevels()->street, .kind = GroundKind::street})};
    if (sampleField(walk, x, y) < CLIP()->floorMax) return base::Array<base::Ref<Surface>>{base::make<Surface>({.y = 0, .kind = GroundKind::floor})};
    const base::Array<base::Ref<Surface>> out{};
    if (!open(x, y))
      out.push(painted(x, y) ? base::make<Surface>({.y = cityLevels()->deck, .kind = GroundKind::deck})
                             : base::make<Surface>({.y = ROOF_Y, .kind = GroundKind::roof}));
    // The promenade reaches under the deck's edge (plates/geometry.ts).
    if (overlook && x > overlook->west && x < overlook->east && y > overlookNorth(*overlook, overlook->west) - OVERLOOK_UNDERCUT) {
      out.push(base::make<Surface>({.y = overlook->floor, .kind = GroundKind::promenade}));
    }
    // The lower street lies under the whole corner behind a base (plates/geometry.ts); the eye meets it in the drops.
    if (map->bases.some([&](base::Ref<sim::MapBase> b) {
          const auto f =
              baseDropFloor(base::make<BaseDropFloorMap>({.width = map->width}), base::make<BaseDropFloorBase>({.x = b->x, .y = b->y, .r = b->r}));
          return x >= f->west && x <= f->east && y >= f->north && y <= f->south;
        })) {
      out.push(base::make<Surface>({.y = cityLevels()->gallery, .kind = GroundKind::gallery}));
    }
    return out;
  };
}

}  // namespace cl::client
