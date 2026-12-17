// The ground the renderer draws at a map point, as worldView.ts and the painted plates lay it out: the walkable
// floor at 0, the bank's deck (the painted plates' receiver, or the kit roof where no plate is delivered), the
// gallery and street of the lower city outside the map, the promenade under District's opening, and the lower street
// under the open drops beside the bases (the plate shader cuts the deck there). Street dressing stands on the deck
// and is left out where the deck is open.
#pragma once

#include "base/base.h"
#include "client/world/fields.h"
#include "client/world/shopPlan.h"
#include "sim/content/data.h"

namespace cl::client {

CL_ENUM(GroundKind, floor, deck, roof, gallery, street, promenade);

struct Surface {
  double y;
  GroundKind kind;
};
CL_FIELDS(Surface, y, kind);

/** The open terraces beside a base: the plate shader's inBaseOverlook (plates/material.ts), in map terms. */
bool inBaseDrop(base::Ref<sim::MapData> map, double x, double y);

/** Where the bank has no deck: the drops beside the bases and District's opening over the lower promenade. */
base::Fn<bool(double, double)> openDrop(base::Ref<sim::MapData> map);

/** Whether any part of a footprint reaches over an open drop (corners, edge midpoints and centre). */
bool overDrop(base::Fn<bool(double, double)> open, base::Ref<StreetVolume> v);

/**
 * The surfaces drawn at a point, highest first. `painted(x, y)`: whether a painted plate is delivered for the point's
 * cell (then the kit roof is left out and the plate's deck is the bank's top).
 */
base::Fn<base::Array<base::Ref<Surface>>(double, double)> drawnGround(base::Ref<sim::MapData> map, base::Ref<Field> walk,
                                                                      base::Fn<bool(double, double)> painted);

}  // namespace cl::client
