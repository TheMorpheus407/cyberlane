#pragma once

#include <string>
#include <tuple>

#include "base/base.h"
#include "client/world/fields.h"
#include "sim/content/data.h"

namespace cl::client {

/** Camp type to the part that marks its pad. */
// The native workstations already contain the wash rack, vending cabinet and battery cages.
// The salvage cage stands separately so the hoist retains its working clearance.
base::Record<std::string> CAMP_TELL();

struct KitDims {
  /** width, height, length (x, y, z) in metres, and the bounding box, as in art/world/world_table.json. */
  base::Array<double> dims;
  base::Array<double> bbox_min;
  base::Array<double> bbox_max;
};
CL_FIELDS(KitDims, dims, bbox_min, bbox_max);

CL_ENUM(Layer, floor, roof, wall, edge, cover, camp, base_, objective, scenery);

struct WorldPlacementWithin {
  double x;
  double y;
  double r;
};
CL_FIELDS(WorldPlacementWithin, x, y, r);

struct WorldPlacement {
  std::string part;
  Layer layer;
  /** Map position (x, y = world x, z) of the part's origin, its height above the ground, yaw (radians, three.js). */
  double x;
  double y;
  double elev;
  double yaw;
  /** Scale along the part's own axes. */
  double sx;
  double sy;
  double sz;
  /** Floor tiles: their floor kind (they are clipped to it). */
  base::Opt<FloorKind> floor = base::none;
  /** Looks like it blocks movement (a wall, a box, a frame): must stand outside every walkable cell. */
  bool solid;
  /** A solid part that may stand on walkable cells inside this circle (a body the core makes solid: the Wrecker). */
  base::Opt<base::Ref<WorldPlacementWithin>> within = base::none;
};
CL_FIELDS(WorldPlacement, part, layer, x, y, elev, yaw, sx, sy, sz, floor, solid, within);

struct PlaceOpts {
  base::Opt<std::string> part = base::none;
  base::Opt<Layer> layer = base::none;
  base::Opt<double> x = base::none;
  base::Opt<double> y = base::none;
  base::Opt<double> elev = base::none;
  base::Opt<double> yaw = base::none;
  base::Opt<double> sx = base::none;
  base::Opt<double> sy = base::none;
  base::Opt<double> sz = base::none;
  base::Opt<FloorKind> floor = base::none;
  base::Opt<bool> solid = base::none;
  base::Opt<base::Ref<WorldPlacementWithin>> within = base::none;
};
CL_FIELDS(PlaceOpts, part, layer, x, y, elev, yaw, sx, sy, sz, floor, solid, within);

base::Ref<WorldPlacement> place(std::string part, Layer layer, double x, double y, double yaw, base::Ref<PlaceOpts> opts = base::make<PlaceOpts>({}));

/** Yaw (three.js, about +Y) that turns a part's +Z towards map direction (nx, ny). */
double yawTowards(double nx, double ny);

/** Corners of a part's footprint on the map (its bounding box in local x, z, grown by `margin`). */
base::Array<std::tuple<double, double>> footprint(base::Ref<WorldPlacement> p, base::Ref<KitDims> k, double margin = 0);

/** Height a part hides behind it at the game camera (52 degrees since the look pass, camera.ts): 0.78 of its top above the ground. */
double hidesNorth(double elev, base::Ref<KitDims> k, double sy = 1);

/**
 * A part on the block just behind the walkable rim, seen from (cx, cy) along one of `angles`: its front faces back
 * towards (cx, cy), it stands on the roof (`elev`), its footprint and the floor its height hides lie on blocked
 * ground. The first angle that fits wins; null if none does.
 */
base::Null<base::Ref<WorldPlacement>> onBlockBehindRim(base::Ref<Field> walk, double cx, double cy, std::string part, base::Ref<KitDims> k,
                                                       double elev, base::Array<double> angles);

void scenery(base::Ref<sim::MapData> map, base::Ref<Field> walk, base::Record<base::Ref<KitDims>> kit, base::Array<base::Ref<WorldPlacement>> out);

}  // namespace cl::client
