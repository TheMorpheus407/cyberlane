// What a Program cast looks like to its effect: where it starts, where it aims, its area, when it releases.

#pragma once

#include "base/base.h"

namespace cl::client {

struct SudoFxCastShape {
  double unitId;
  /** Caster on the ground. */
  double ox;
  double oy;
  /** Aim point on the ground. */
  double ax;
  double ay;
  /** Unit vector from the caster to the aim point, and its yaw for a mesh whose +Z runs along it. */
  double ux;
  double uy;
  double yaw;
  /** Tail tip (the muzzle) at the key press: ground x, height, ground y. */
  double mx;
  double mh;
  double my;
  double radius;
  double angleDeg;
  double length;
  double width;
  /** Seconds from the key press to the release. */
  double windup;
  double teamHex;
};
CL_FIELDS(SudoFxCastShape, unitId, ox, oy, ax, ay, ux, uy, yaw, mx, mh, my, radius, angleDeg, length, width, windup, teamHex);

}  // namespace cl::client
