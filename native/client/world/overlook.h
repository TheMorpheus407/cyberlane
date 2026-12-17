#pragma once

#include <string>

#include "base/base.h"
#include "sim/content/data.h"

namespace cl::client {

/**
 * The bottom lane of District runs along the edge of the upper city. Behind the balustrade of its south curb the
 * deck is open: the eye goes down to a promenade of the lower city, lined with lit fronts under the lane. The
 * opening follows the lane's south curb along its straight middle stretch and reaches to the map's south edge,
 * where the lower city's own gallery continues at the same level.
 */
struct Overlook {
  double west;
  double east;
  /** The x of the lane's southernmost point and the opening's north edge there. */
  double apexX;
  double apexY;
  /** How much the north edge recedes per metre away from the apex (the lane bends north on both sides). */
  double slope;
  /** Height of the promenade's floor. */
  double floor;
};
CL_FIELDS(Overlook, west, east, apexX, apexY, slope, floor);

/** The deck is open beside each base, between the base's rim and this far beyond it (two wedges, plates/material.ts). */
inline constexpr double BASE_DROP_REACH = 24;

struct BaseDropFloorMap {
  double width;
};
CL_FIELDS(BaseDropFloorMap, width);

struct BaseDropFloorBase {
  double x;
  double y;
  double r;
};
CL_FIELDS(BaseDropFloorBase, x, y, r);

struct BaseDropFloorResult {
  double west;
  double east;
  double north;
  double south;
};
CL_FIELDS(BaseDropFloorResult, west, east, north, south);

/**
 * The floor of the lower street under a base's two openings: from the base to the map edge behind it and as far
 * north as the openings reach. Under the closed deck around them it is hidden.
 */
base::Ref<BaseDropFloorResult> baseDropFloor(base::Ref<BaseDropFloorMap> map, base::Ref<BaseDropFloorBase> base_);

/** The promenade's floor reaches this far north under the deck: a steep look under the balustrade meets floor. */
inline constexpr double OVERLOOK_UNDERCUT = 3;

struct SouthOverlookMap {
  std::string id;
  base::Array<sim::WalkShape> walkable;
};
CL_FIELDS(SouthOverlookMap, id, walkable);

base::Null<base::Ref<Overlook>> southOverlook(base::Ref<SouthOverlookMap> map);

/** The opening's north edge at an x between its west and east ends. */
double overlookNorth(base::Ref<Overlook> o, double x);

bool inOverlook(base::Null<base::Ref<Overlook>> o, double x, double y);

struct BoxInOverlookBox {
  double left;
  double right;
  double top;
  double bottom;
};
CL_FIELDS(BoxInOverlookBox, left, right, top, bottom);

/** Whether a box (map coordinates) reaches into the opening. The north edge is highest at the apex. */
bool boxInOverlook(base::Null<base::Ref<Overlook>> o, base::Ref<BoxInOverlookBox> box);

/** The same test for a shader: `overlook` is (west, east, apexX, apexY), `overlookSlope` the slope. */
inline const std::string OVERLOOK_GLSL = /* glsl */
    "\n"
    "  uniform vec4 overlook;\n"
    "  uniform float overlookSlope;\n"
    "  bool inSouthOverlook(vec2 xz) {\n"
    "    return xz.x > overlook.x && xz.x < overlook.y && xz.y > overlook.w - abs(xz.x - overlook.z) * overlookSlope;\n"
    "  }\n";

struct OverlookUniformsResult {
  base::Array<double> overlook;
  double overlookSlope;
};
CL_FIELDS(OverlookUniformsResult, overlook, overlookSlope);

/** Uniform values for OVERLOOK_GLSL; an opening that contains nothing where the map has none. */
base::Ref<OverlookUniformsResult> overlookUniforms(base::Null<base::Ref<Overlook>> o);

}  // namespace cl::client
